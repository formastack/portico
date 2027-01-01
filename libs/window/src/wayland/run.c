/* Wayland dispatch, input, frame pacing and native surface lifetime. */
#include "wayland/internal.h"

#include <time.h>

/* portico_window_set_cursor is a public, context-free API; it reaches the active
 * app's platform through this single static pointer. Set at the top of
 * portico_window_run_wayland, cleared at exit. Documented as thread-affine:
 * callers must drive it from the same thread that runs portico_window_run. */
thread_local wp_platform *g_active_pl = nullptr;

/* Theme watcher callback: invoked on the window main thread (delivered
 * through the wakeup seam) when the portal emits a SettingChanged for
 * org.freedesktop.appearance.color-scheme. */
static void wp_on_color_scheme_changed(portico_window_color_scheme scheme, void *user) {
    wp_platform *pl = user;
    if (!pl || !pl->ui)
        return;
    portico_window__ui_set_color_scheme(pl->ui, scheme);
    pl->animation_frame_requested = true;
}

/* Accessibility-preference watcher callback (ADR-0075): same delivery path
 * as the theme watcher. Applies the three OS accessibility preferences to
 * ui directly — this is the "last mile" that ui cannot own: ui is
 * headless and policy-free, window is the layer that can see the OS. */
static void wp_on_a11y_prefs(const portico_window_a11y_prefs *prefs, void *user) {
    wp_platform *pl = user;
    if (!pl || !pl->ui)
        return;
    portico_window__ui_set_a11y_prefs(pl->ui, prefs);
    pl->animation_frame_requested = true;
}

/* Main thread: fractional presentation through wp_viewporter is active once
 * the compositor sent a fractional preferred scale and a viewport exists. */
static bool wp_fractional_viewport(const wp_platform *pl) {
    return pl->viewport && pl->has_fractional_scale;
}

/* Main thread: the geometry of a buffer rendered for the current logical size
 * and scale. Its buffer_w/h are the swapchain extent to render at. */
static portico_window_surface_geometry wp_current_geometry(const wp_platform *pl) {
    return portico_window_surface_geometry_for(pl->width, pl->height, pl->scale,
                                               wp_fractional_viewport(pl));
}

/* Diagnostics go to stderr, never stdout: a consumer's stdout may be an
 * IPC wire (see the host logger). */
static void log_raw(const portico_window_input *in) {
    static const char *names[PORTICO_WINDOW_BUTTON_COUNT] = {"left", "right", "middle", "back",
                                                             "forward"};
    for (int b = 0; b < PORTICO_WINDOW_BUTTON_COUNT; b++) {
        if (in->mouse_pressed[b])
            fprintf(stderr, "[raw] mouse press   %s\n", names[b]);
        if (in->mouse_released[b])
            fprintf(stderr, "[raw] mouse release %s\n", names[b]);
    }
    if (in->scroll_x != 0.0f || in->scroll_y != 0.0f || in->scroll_pixels_x != 0.0f ||
        in->scroll_pixels_y != 0.0f)
        fprintf(stderr, "[raw] scroll dx=%.2f dy=%.2f px dx=%.2f dy=%.2f\n", in->scroll_x,
                in->scroll_y, in->scroll_pixels_x, in->scroll_pixels_y);
    for (uint32_t k = 0; k < in->key_count; k++)
        fprintf(stderr, "[raw] key %d %s%s\n", in->keys[k].key,
                in->keys[k].pressed ? "down" : "up  ", in->keys[k].repeat ? " (repeat)" : "");
}

static void wp_drain_input(wp_platform *pl, portico_window_input *in, float dt, bool trace) {
    portico_window_input_drain(&pl->acc, in,
                               (portico_window_point){(float)pl->width, (float)pl->height}, dt);
    wp_ime_drain(pl, in);
    portico_window_wayland__tablet_fill_input(in);
    if (trace)
        log_raw(in);
}

static void wp_trace_decision(wp_pace_trace *trace, uint64_t token,
                              const portico_window_pace_inputs *in,
                              const portico_window_pace_decision *d, int64_t build_ns) {
    wp_pace_trace_add(
        trace, (wp_pace_trace_sample){.event = WP_PACE_TRACE_DECISION,
                                      .now_ns = portico_window_now_ns(),
                                      .pulse_token = token,
                                      .decision = {.action = d->action,
                                                   .request = d->request_pulse,
                                                   .pending = in->pulse_pending,
                                                   .fired = in->pulse_fired,
                                                   .damaged = in->chrome_damaged,
                                                   .forced = in->surface_needs_paint,
                                                   .host_animation = in->host_animating,
                                                   .ui_animation = in->ui_animating,
                                                   .host_skip = in->host_skip_render,
                                                   .host_static = in->host_static,
                                                   .has_content = in->has_host_content,
                                                   .input = in->input_active,
                                                   .caret = in->caret_ticking,
                                                   .pulse_without_buffer = in->pulse_without_buffer,
                                                   .build_ns = build_ns}});
}

/* ------------------------------------------------------------------ */
/*  Run                                                                */
/* ------------------------------------------------------------------ */

int portico_window_run_wayland(const portico_window_opts *cfg) {

    const portico_window_ui_host *ui = cfg->ui;
    bool attached = false;
    wp_pace_trace *present_trace = nullptr;
    const char *trace_path = nullptr;
    int trace_fd = -1;
    int rc = 1; /* pessimistic; set to 0 only on success */

    wp_platform pl = {
        .running = true,
        .width = cfg->width > 0 ? cfg->width : 960,
        .height = cfg->height > 0 ? cfg->height : 720,
        .scale = 1.0f,
        .pending_scale = 1.0f,
        .a11y_running = false,
        .a11y_fd = -1, /* so the cleanup guards are correct even if
                        * we fail before the bridge is started */
        .wakeup_fd = -1,
        .presentation_clock_id = -1,
        .repeat_fd = -1,
        .repeat_rate = 25,
        .repeat_delay = 250,
    };

    /* Publish `pl` as the active app instance so the context-free
     * portico_window_set_cursor() can reach it. Cleared on the way out (success
     * or fail). */
    g_active_pl = &pl;

    /* --- Wayland connection + globals ---------------------------- */
    pl.display = wl_display_connect(nullptr);
    if (pl.display)
        portico_window_fd_open_record(wl_display_get_fd(pl.display), WINDOW_FD_DISPLAY);
    if (!pl.display) {
        fprintf(stderr, "no Wayland display (is a compositor running?)\n");
        /* Unpublish before the stack frame dies: the globals must never
         * outlive `pl` (an portico_window_set_cursor after a failed start would
         * otherwise read freed stack). Same invariant as the fail path. */
        g_active_pl = nullptr;
        return 1;
    }

    wp_cursor_begin();

    /* Cross-thread wakeup seam: an eventfd in wp_pump_events' poll set, plus
     * a kick that writes to it. Must exist before the theme watcher starts
     * (its pump thread posts through this seam). Created only after the
     * early return above so that path cannot leak the fd or leave a kick
     * registered against stack memory. */
    pl.wakeup_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (pl.wakeup_fd >= 0) {
        portico_window_fd_open_record(pl.wakeup_fd, WINDOW_FD_WAKEUP);
        portico_window_platform_wakeup_set_kick(wp_wakeup_kick, &pl);
    }

    if (!wp_init_keyboard(&pl) || !wp_bind_globals(&pl))
        goto fail;

    if (!wp_create_window(&pl, cfg))
        goto fail;

    /* If no output reported yet (rare), keep the default scale = 1; the
     * frame loop will pick up changes via pl.pending_scale. */
    if (pl.pending_scale > 0.0f) {
        pl.scale = pl.pending_scale;
        portico_window_emit_scale(pl.scale);
    }

    const portico_window_surface_geometry init_geometry = wp_current_geometry(&pl);
    portico_window_surface surface = {.kind = PORTICO_WINDOW_SURFACE_WAYLAND,
                                      .display = pl.display,
                                      .window = pl.surface,
                                      .width = init_geometry.buffer_w,
                                      .height = init_geometry.buffer_h,
                                      .scale = pl.scale};
    const portico_window_ui_services services = {.clipboard_set_text = wp_clip_set_text,
                                                 .clipboard_request_text = wp_clip_request_text,
                                                 .start_drag = wp_start_drag,
                                                 .user = &pl};
    if (output_attach(cfg, &surface, &services,
                      cfg->dark || portico_window_system_prefers_dark()) != PORTICO_WINDOW_OK)
        goto fail;
    attached = true;
    portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_RESUMED);
    const char *trace_env = getenv("PORTICO_TRACE_PACE");
    if (trace_env && strcmp(trace_env, "1") == 0) {
        trace_path = getenv("PORTICO_TRACE_PACE_FILE");
        pl.pace_trace = calloc(1, sizeof *pl.pace_trace);
        if (output_threaded(cfg))
            present_trace = calloc(1, sizeof *present_trace);
        trace_fd = wp_pace_trace_connect(getenv("PORTICO_TRACE_PACE_FD"), pl.presentation_clock_id);
        if (pl.pace_trace) {
            pl.pace_trace->stream_fd_plus_one = trace_fd + 1;
            pl.pace_trace->stream_name = "main";
        }
        if (present_trace) {
            present_trace->stream_fd_plus_one = trace_fd + 1;
            present_trace->stream_name = "presenter";
        }
    }
    wp_present_context pctx = {
        .pl = &pl,
        .cfg = cfg,
        .trace = present_trace,
    };

    wp_presenter_start(&pctx);

    /* --- Frame loop --------------------------------------------------
     * Presentation is paced by the display, not by this loop (ADR-0122).
     *
     * The surface still presents non-blocking (Mailbox, see the presentation adapter
     * above) so that acquiring an image can never freeze input handling — but
     * the loop no longer *times* anything itself. It subscribes to the
     * compositor's frame grant (wl_surface.frame, armed in wp_request_pulse
     * before each commit) and draws when that grant arrives. The display's
     * refresh is the cadence: 120/144 Hz panels are followed rather than
     * clamped to an assumed 60 Hz, and the client clock can no longer beat
     * against the compositor's latch (the old micro-stutter).
     *
     * portico_window_pacer (display_pacer.h) is the single authority for the cadence and
     * owns the whole decision: paint, skip, or quiesce — plus the poll budget.
     * Two properties are structural, not incidental:
     *
     *   - A zero-render skip (portico_window_request_frame_skip_render) advances the
     *     cadence exactly like a paint. The pulse train, not an arithmetic
     *     deadline derived from the last *paint*, is the schedule, so the
     *     deadline can never land in the past and spin a core.
     *   - Animations are evaluated against the compositor's pulse timestamp
     *     (`sim_ns`), not against the wall clock when the frame was built.
     *
     * A ui-only host reaches full quiescence (no pending frame at all, the
     * loop blocking in poll()); a host with frame callbacks keeps at least the low
     * idle tick so its cfg->build can observe state it owns. */
    portico_window_pacer pacer;
    portico_window_pacer_init(&pacer);

    int frame_no = 0;
    /* Hosts with a canvas callback own opaque content: only they can say
     * whether it moved, so they never reach full quiescence (the pacer keeps
     * at least the low idle tick running cfg->build). Constant for the run. */
    const bool has_host_content = output_content(cfg);
    const bool frame_only = output_frame_only(cfg);
    /* Sticky until a frame containing the latest ui build is actually
     * presented. Layout/draw hashes compare consecutive builds; without this
     * host-side latch an acquire timeout could let the next identical build
     * look clean and permanently skip content that never reached screen. */
    bool surface_needs_paint = true;
    /* No frame pending: block in poll() until something external happens.
     * Seeded false so the first iteration always runs the build. */
    bool quiesced = false;
    /* Poll budget for the next iteration (ns). 0 = "no deadline, use the cap".
     * portico_window_pacer_tick guarantees this is `>= 1` whenever it is not quiescing,
     * which is what makes a 0 ms poll — and the 100% CPU spin it caused —
     * unreachable. */
    long long wait_ns = 0;
    long long last_sim_ns = 0;
    double prev_cx = pl.acc.cx, prev_cy = pl.acc.cy;

    pl.ui = ui;

    /* Live colour-scheme watching: only when not forcing dark. The watcher
     * pumps the portal on its own thread and posts through the wakeup seam;
     * the callback runs on this thread (via portico_window_platform_wakeup_drain in
     * wp_pump_events) and updates the ui theme in place — the next frame
     * renders with the new palette. -1 means the feature is unavailable
     * (no libsystemd at build time, or portal unreachable) — silently
     * degrade to the startup-only query. The backend uses its reserved
     * internal slot (theme_watch_internal.h), never the host's public
     * portico_window_color_scheme_watch registration. */
    pl.theme_watching = false;
    pl.a11y_prefs_watching = false;
    pl.a11y_fd = -1;
    if (!cfg->dark)
        pl.theme_watching =
            (portico_window_theme__watch_backend(wp_on_color_scheme_changed, &pl) == 0);

    /* Accessibility preferences (ADR-0075): apply the OS's
     * reduced-motion / high-contrast / text-scale preferences to ui at
     * startup, then watch for live changes through the same shared portal
     * pump as the theme (backend slot, a11y_prefs_internal.h). Applied
     * unconditionally — accessibility is not opt-in. */
    {
        portico_window_a11y_prefs prefs = portico_window_a11y_prefs_query();
        portico_window__ui_set_a11y_prefs(ui, &prefs);
    }
    pl.a11y_prefs_watching = (portico_window_a11y_prefs__watch_backend(wp_on_a11y_prefs, &pl) == 0);

    /* Accessibility bridge: connect to the host a11y subsystem. Fail-soft:
     * if the bridge is unavailable we silently skip — the app still runs.
     * The bus fd (Linux) joins the wp_pump_events poll set (internal integration
     * point, src/a11y/a11y_internal.h), so method calls are answered on this thread. */
    pl.a11y_running = (portico_window_a11y_init() == 0);
    if (pl.a11y_running)
        pl.a11y_fd = portico_window_a11y__fd();

    const bool trace_pace = pl.pace_trace != nullptr;
    uint32_t coalesced_motions = 0;
    bool pulse_from_paint = false;

    while (pl.running) {
        /* --- 1. Sleep until the display grants a frame, or something -----
         * external needs us (input, a wakeup-seam callback, an a11y event).
         * The budget comes straight from the pacer; it is never re-derived
         * here from render timestamps, and never 0 while a frame is pending.
         * The cap keeps the sd-bus fd's poll mask fresh while we wait on a
         * pulse that arrives on the display fd anyway. */
        /* Quiescent polling refreshes the sd-bus mask. Host timers and the
         * outstanding grant have independent deadlines. A host timer or an
         * interrupted poll cannot expire a grant early. */
        int64_t budget_ns = quiesced ? pacer.poll_cap_ns : wait_ns;
        if (pl.watchdog.deadline_ns > 0 || pl.wake_deadline_ns > 0) {
            const int64_t poll_start = portico_window_now_ns();
            budget_ns = portico_window_wake_clamp(pl.watchdog.deadline_ns, poll_start, budget_ns);
            budget_ns = portico_window_wake_clamp(pl.wake_deadline_ns, poll_start, budget_ns);
        }
        const int timeout_ms = (int)portico_window_wake_ns_to_ms_ceil(budget_ns);
        bool woke_on_event = wp_pump_events(&pl, timeout_ms);
        if (wl_display_get_error(pl.display) != 0 ||
            (pl.has_presenter_thread &&
             atomic_load_explicit(&pl.presenter_error, memory_order_acquire) != PORTICO_WINDOW_OK))
            goto fail;
        if (!pl.running)
            break;
        if (pl.has_presenter_thread &&
            atomic_exchange_explicit(&pl.presenter_retry, false, memory_order_acquire)) {
            wp_presenter_on_present_aborted(&pl);
            surface_needs_paint = true;
            quiesced = false;
            if (!pl.frame_cb_pending)
                pulse_from_paint = false;
        }
        /* --- 2. Classify what woke us ---------------------------------- */
        bool pulse_fired = pl.frame_cb_fired;
        long long pulse_time = pl.frame_cb_time_ns;
        pl.frame_cb_fired = false;
        if (pulse_fired)
            pulse_from_paint = false;

        long long now = portico_window_now_ns();
        const bool host_wake_due = portico_window_wake_take_due(&pl.wake_deadline_ns, now);

        const wp_pulse_status pulse_status =
            wp_pulse_check(&pl.watchdog, pulse_from_paint ? pl.pulse_token : 0, now);
        if (pulse_status == WP_PULSE_SUBMISSION_TIMEOUT) {
            fprintf(stderr, "Wayland frame submission stalled for %u ms\n",
                    (unsigned)WP_FRAME_SUBMISSION_TIMEOUT_MS);
            if (trace_pace)
                wp_pace_trace_add(pl.pace_trace, (wp_pace_trace_sample){
                                                     .event = WP_PACE_TRACE_SUBMISSION_STALL,
                                                     .now_ns = now,
                                                     .pulse_token = pl.pulse_token,
                                                     .timeout_ms = WP_FRAME_SUBMISSION_TIMEOUT_MS,
                                                 });
            /* Recheck a publication once in case a custom adapter returned
             * an empty claim. Never replace an outstanding ticket or grant. */
            if (pl.has_presenter_thread) {
                atomic_store_explicit(&pl.claim_recheck, pl.pulse_token, memory_order_release);
                sem_post(&pl.present_sem);
            }
        } else if (pulse_status == WP_PULSE_CALLBACK_TIMEOUT) {
            if (trace_pace) {
                wp_pace_trace_add(pl.pace_trace, (wp_pace_trace_sample){
                                                     .event = WP_PACE_TRACE_TIMEOUT,
                                                     .now_ns = now,
                                                     .pulse_token = pl.pulse_token,
                                                     .timeout_ms = WP_FRAME_CALLBACK_TIMEOUT_MS,
                                                 });
            }
            wp_cancel_pulse(&pl);
            pulse_from_paint = false;
        }

        /* A requested frame callback travels with the next commit. Even
         * a quiet UI must leave it for the worker preparing its buffer. */
        const bool awaiting_commit = pulse_from_paint && pl.frame_cb_pending &&
                                     atomic_load_explicit(&pl.watchdog.committed_token,
                                                          memory_order_acquire) < pl.pulse_token;

        /* Coalesce continuous pointer motion (including during drags) while a
         * compositor pulse is already in flight: keep the latest coordinates in
         * pl.acc and wait for the vsync pulse instead of burning 500-1000 Hz
         * mid-frame UI rebuilds that the pacer would immediately skip. */
        const bool geometry_changed = pl.resized ||
                                      (pl.pending_scale > 0.0f && pl.pending_scale != pl.scale) ||
                                      pl.configure_needs_build;
        if (portico_window_pace_coalesce_motion(pl.frame_cb_pending, pulse_fired, woke_on_event,
                                                portico_window_input_discrete(&pl.acc),
                                                geometry_changed, host_wake_due,
                                                pl.animation_frame_requested)) {
            if (trace_pace)
                coalesced_motions++;
            continue;
        }

        bool input_active = portico_window_input_active(&pl.acc, &prev_cx, &prev_cy);

        /* --- 3. Anything to do this iteration? -------------------------
         * Fully quiesced with no wake reason: no build, no GPU, straight back
         * to poll(). A non-input event (theme change, a11y, configure/scale)
         * or a due host deadline runs one build so ui/host see the new state. */
        if (quiesced && !input_active && !pulse_fired && !woke_on_event && !host_wake_due &&
            !pl.animation_frame_requested && !pl.configure_needs_build) {
            if (pl.hints.suspended)
                continue;
            portico_window_pace_inputs idle_in = {
                .now_ns = now,
                .refresh_ns = pl.refresh_ns,
                .have_pulse_source = true,
                .time_source = PORTICO_WINDOW_TIME_COMPOSITOR,
                .has_host_content = has_host_content,
                .pulse_pending = pl.frame_cb_pending,
                .pulse_without_buffer = pl.frame_cb_pending && !pulse_from_paint,
            };
            portico_window_pace_decision idle_d = portico_window_pacer_tick(&pacer, &idle_in);
            if (trace_pace)
                wp_trace_decision(pl.pace_trace, pl.pulse_token, &idle_in, &idle_d, 0);
            quiesced = idle_d.action == PORTICO_WINDOW_PACE_QUIESCE;
            wait_ns = idle_d.wait_timeout_ns;
            if (quiesced && !awaiting_commit)
                wp_cancel_pulse(&pl);
            continue;
        }

        /* --- 4. Sample the host's per-frame declarations --------------- */
        bool host_animating = pl.animation_frame_requested;
        pl.animation_frame_requested = false;

        /* Scale change (e.g. surface dragged to a HiDPI output): apply
         * the new buffer scale, resize the swapchain in device pixels,
         * and tell ui so its replay transform matches. The first frame
         * after a resize/scale must always paint (the swapchain contents
         * were discarded), so remember it for the skip decision below. */
        bool resized_this_frame = false;
        /* Only the loop's own state changes here. The surface's buffer scale,
         * viewport destination and opaque region are NOT touched: they are
         * double-buffered state the next commit applies to whatever buffer it
         * carries, and the buffer on screen (or in flight on the presenter)
         * was rendered at the old size and scale. Staging early showed that
         * buffer stretched for a frame and, with an integer scale it is not a
         * multiple of, is a fatal wl_surface `invalid_size` error. The new
         * geometry travels with the first frame rendered for it. */
        if (pl.pending_scale > 0.0f && pl.pending_scale != pl.scale) {
            pl.scale = pl.pending_scale;
            wp_cursor_rescale(&pl);
            portico_window_emit_scale(pl.scale);
            portico_window__ui_set_scale(ui, pl.scale);
            pl.resized = true;
        }
        if (pl.resized) {
            pl.resized = false;
            resized_this_frame = true;
        }

        /* Bind this build to one configure before callbacks can enter a
         * nested event loop (for example, a portal dialog). */
        const portico_window_frame_configure configure = pl.configure;
        /* Consume only the state this frame observed. A nested dispatch
         * during build can request another full paint, even at this size. */
        if (resized_this_frame || pl.configure_needs_paint)
            surface_needs_paint = true;
        const bool saw_configure = pl.configure_needs_build;
        pl.configure_needs_paint = false;
        pl.configure_needs_build = false;
        const bool surface_forced = surface_needs_paint;
        const portico_window_surface_geometry frame_geometry = wp_current_geometry(&pl);
        const float frame_scale = pl.scale;
        const bool crop_to_surface = cfg->presenter && cfg->presenter->crop_to_surface &&
                                     pl.viewport && !pl.state.fullscreen && !pl.state.maximized &&
                                     portico_window_surface_geometry_can_crop(&frame_geometry);
        /* --- 5. Simulation clock (INV-PACE-04) -------------------------
         * Time-based UI advances on the compositor's pulse timestamp when a
         * grant was delivered, not on the wall clock at build time. That is
         * what makes an eased value land where the display will actually show
         * it, instead of one frame early or late depending on how long the
         * build happened to take. */
        long long sim_ns = pulse_fired ? pulse_time : now;
        if (sim_ns <= 0)
            sim_ns = now;
        /* Fallback step for the first frame and for a pulse that did not
         * advance: one display period, so an animation started at startup is
         * not implicitly assumed to run at 60 Hz on a 120 Hz panel
         * (INV-PACE-02). */
        float dt = (float)((double)(pl.refresh_ns > 0 ? pl.refresh_ns
                                                      : PORTICO_WINDOW_PACE_DEFAULT_REFRESH_NS) *
                           1e-9);
        if (last_sim_ns > 0 && sim_ns > last_sim_ns) {
            dt = (float)((double)(sim_ns - last_sim_ns) * 1e-9);
            /* A long stall (window hidden, compositor pause) must not fast
             * -forward an animation in one jump; clamp like the old loop. */
            if (dt > 0.25f)
                dt = 0.25f;
        }
        portico_window_input in;
        /* A raw frame callback runs only after a display grant. While
         * waiting, keep its edges and simulation clock in the accumulator. */
        if (!frame_only) {
            last_sim_ns = sim_ns;
            wp_drain_input(&pl, &in, dt, cfg->log_raw);
        }

        const int64_t build_t0 = trace_pace ? portico_window_now_ns() : 0;
        portico_window__ui_frame(ui, frame_only ? nullptr : &in, &pl.ui_frame);
        const int64_t build_ns = trace_pace ? (portico_window_now_ns() - build_t0) : 0;

        /* Push the live semantic tree to the accessibility bridge only when the
         * UI tree actually changed (ADR-0103). No-op when inactive. */
        if (pl.a11y_running && ui && (pl.ui_frame.damaged || resized_this_frame))
            (void)portico_window_a11y_update(ui);

        portico_window_cursor_follow(pl.ui_frame.cursor);

        /* IM: per-widget enable/disable, surrounding-text reports, and the
         * IME candidate-window rectangle (owns every text-input-v3 request;
         * see wp_ime_update). */
        wp_ime_update(&pl);

        /* --- 6. Pace ---------------------------------------------------
         * The pacer decides paint / skip / quiesce and the next budget. The
         * paint/skip precedence is unchanged from the previous loop; only the
         * schedule moved into the pacer. Note that portico_window_request_frame_skip_render
         * is the more specific promise and outranks a stale animation request,
         * while chrome damage, a resize, and the not-yet-presented latch still
         * force a real paint because they change what is on screen. */
        bool chrome_damaged = pl.ui_frame.damaged;
        /* A caret asks for a frame only when its phase flipped, and ui is
         * the single authority for that comparison (ADR-0151): it is the only
         * component that knows which phase reached the display. The host
         * never models a blink. */
        const bool caret_ticking = pl.ui_frame.caret_ticking;

        /* Include any request_animation_frame() raised inside build() so the
         * pacer never quiesces on the very frame the host asked to stay active. */
        if (pl.animation_frame_requested && pl.configure.generation == configure.generation) {
            host_animating = true;
            pl.animation_frame_requested = false;
        }

        portico_window_pace_inputs pace_in = {
            .now_ns = now,
            .pulse_time_ns = pulse_time,
            .refresh_ns = pl.refresh_ns,
            .pulse_fired = pulse_fired,
            .pulse_pending = pl.frame_cb_pending,
            .pulse_without_buffer = pl.frame_cb_pending && !pulse_from_paint,
            .have_pulse_source = true,
            .time_source = PORTICO_WINDOW_TIME_COMPOSITOR,
            .input_active = input_active,
            .host_animating = host_animating,
            .host_skip_render = pl.frame_skip_render && !(frame_only && input_active),
            .host_static = pl.record_static && !(frame_only && input_active),
            .has_host_content = has_host_content,
            .chrome_damaged = chrome_damaged,
            .caret_ticking = caret_ticking,
            .surface_needs_paint = surface_forced,
            .ui_animating = pl.ui_frame.animating,
        };
        /* The declarations are consumed here and must be re-issued every
         * frame, so a stale flag can never skip a frame the host wanted
         * painted. */
        pl.frame_skip_render = false;
        pl.record_static = false;

        /* Keep servicing explicit host wakes and input while hidden. Map
         * the initial buffer and honour resizes, but park animation pulses
         * until a resume configure forces a fresh presentation. */
        if (pl.hints.suspended && !surface_forced) {
            if (!awaiting_commit) {
                wp_cancel_pulse(&pl);
                pulse_from_paint = false;
            }
            quiesced = true;
            continue;
        }
        portico_window_pace_decision d = portico_window_pacer_tick(&pacer, &pace_in);
        if (trace_pace)
            wp_trace_decision(pl.pace_trace, pl.pulse_token, &pace_in, &d, build_ns);
        quiesced = d.action == PORTICO_WINDOW_PACE_QUIESCE;
        wait_ns = d.wait_timeout_ns;

        /* A bufferless ack here would consume the worker's callback and
         * feedback. Retain the configure and any paint due on an idle tick
         * until its submission completes or the presenter requests retry. */
        if (awaiting_commit) {
            pl.configure_needs_build |= saw_configure;
            surface_needs_paint |= d.action == PORTICO_WINDOW_PACE_PAINT;
            continue;
        }

        /* --- 7. Act ---------------------------------------------------- */
        if (d.action == PORTICO_WINDOW_PACE_PAINT) {
            /* A frame callback can precede the return from WSI. Keep the
             * paint dirty until the worker releases the surface and wakes
             * us. Rebuild from the latest input and configure then. */
            surface_needs_paint = true;
            if (!wp_try_surface(&pl))
                continue;
            if (trace_pace) {
                wp_pace_trace_add(pl.pace_trace, (wp_pace_trace_sample){
                                                     .event = WP_PACE_TRACE_PAINT,
                                                     .now_ns = portico_window_now_ns(),
                                                     .pulse_token = pl.pulse_token,
                                                     .paint =
                                                         {
                                                             .build_ns = build_ns,
                                                             .refresh_ns = pl.refresh_ns,
                                                             .coalesced = coalesced_motions,
                                                             .callback = pulse_fired,
                                                         },
                                                 });
                coalesced_motions = 0;
            }
            surface.width = frame_geometry.buffer_w;
            surface.height = frame_geometry.buffer_h;
            surface.scale = frame_scale;
            portico_window_ticket ticket = {.surface = surface,
                                            .configure = configure,
                                            .width = frame_geometry.logical_w,
                                            .height = frame_geometry.logical_h,
                                            .clear_color = pl.ui_frame.clear_color,
                                            .fractional_viewport = frame_geometry.viewport,
                                            .crop_to_surface = crop_to_surface,
                                            .forced = surface_forced};
            /* A configure, the frame grant and the matching buffer travel together. */
            if (configure.generation > pl.required_paint_generation)
                pl.required_paint_generation = configure.generation;
            const uint64_t previous = pl.pulse_token;
            if (d.request_pulse)
                wp_arm_paint_pulse(&pl, &pulse_from_paint);
            ticket.pulse_token = pl.frame_cb_pending ? pl.pulse_token : 0;
            pl.abortable_feedback = ticket.pulse_token != previous ? ticket.pulse_token : 0;
            if (pl.has_surface_mutex)
                pthread_mutex_unlock(&pl.surface_mutex);
            if (!output_publish(cfg, &ticket))
                goto fail;
            if (pl.has_presenter_thread) {
                sem_post(&pl.present_sem);
            } else {
                if (frame_only) {
                    last_sim_ns = sim_ns;
                    wp_drain_input(&pl, &in, dt, cfg->log_raw);
                }
                const portico_window_ticket *claimed = output_claim(cfg, &ticket);
                const portico_window_result r = wp_draw(&pctx, claimed, &in, pl.pace_trace);
                if (r == PORTICO_WINDOW_RETRY || r == PORTICO_WINDOW_OUTDATED) {
                    wp_abort_paint(&pl, claimed->pulse_token);
                    if (!pl.frame_cb_pending)
                        pulse_from_paint = false;
                    continue;
                }
                if (r != PORTICO_WINDOW_OK)
                    goto fail;
            }
            surface_needs_paint = false;
            if (++frame_no == 1) {
                const portico_window_surface_geometry g = wp_current_geometry(&pl);
                fprintf(stderr,
                        "first frame dispatched: %dx%d logical, %ux%u device (scale=%.2f)\n",
                        pl.width, pl.height, g.buffer_w, g.buffer_h, pl.scale);
            }
        } else {
            /* Render-less cycle (zero-render skip, static host, or quiescent
             * UI). Acknowledge a deferred same-size state/hint configure once
             * build confirmed nothing needed painting; combine with the
             * keepalive frame grant into one bufferless commit so no swapchain
             * image is acquired and no pixels are touched. */
            const bool want_pulse = d.request_pulse && !pl.frame_cb_pending;
            const bool can_ack = !d.paint_deferred && configure.generation > 0;
            if (want_pulse || can_ack) {
                if (!wp_try_surface(&pl)) {
                    /* Revisit a pending configure on the unlock wake, even
                     * if a quiet host has no more input or animation. */
                    if (can_ack)
                        pl.configure_needs_build = true;
                    continue;
                }
                bool acked = false;
                if (can_ack && configure.generation > pl.acked_generation) {
                    if (wp_ack_compatible_locked(&pl, configure)) {
                        acked = true;
                    } else {
                        surface_needs_paint = true;
                        quiesced = false;
                        if (wait_ns <= 0)
                            wait_ns = PORTICO_WINDOW_WAKE_MIN_NS;
                    }
                }
                /* After a failed present a pending ack can only be committed
                 * with a real buffer. Do not strand a new pulse in that case. */
                if (pl.ack_pending_commit) {
                    if (want_pulse)
                        surface_needs_paint = true;
                } else if (acked || want_pulse) {
                    if (want_pulse) {
                        wp_request_pulse(&pl);
                        pulse_from_paint = false;
                    }
                    wp_commit_without_buffer(&pl);
                    wl_display_flush(pl.display);
                }
                if (pl.has_surface_mutex)
                    pthread_mutex_unlock(&pl.surface_mutex);
            }
        }
        if (d.action != PORTICO_WINDOW_PACE_PAINT)
            coalesced_motions = 0;

        /* Fully quiescent now: release the pulse subscription and let the
         * next iteration block in poll() until real input wakes it. The text
         * engine's high-water scratch from an earlier one-off huge paste can
         * also go home (ADR-0072 item 5) — cheap and null-safe; the next
         * shape reallocates what it needs. */
        if (quiesced) {
            wp_cancel_pulse(&pl);
            pulse_from_paint = false;
            portico_window__ui_quiesce(ui);
        }
    }

    rc = 0; /* success — fall through to the unified cleanup below */

    /* --- Cleanup (shared by the success path and every `goto fail`) --- */
fail:
    /* A worker may wait for an accepted post before returning. Close
     * admission and drain it before join. Keep the eventfd alive for any
     * final internal wake, then detach the host after the worker exits. */
    if (pl.wakeup_fd >= 0)
        portico_window_platform_wakeup_close();
    if (!wp_presenter_stop(&pl))
        rc = 1;

    if (attached) {
        portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_PAUSED);
        if (output_detach(cfg) != PORTICO_WINDOW_OK)
            rc = 1;
    }
    output_shutdown(cfg);
    /* Unpublish the active platform before destroying its resources. */
    wp_cursor_cleanup(&pl);
    g_active_pl = nullptr;

    pl.ui = nullptr; /* after this, queued main-thread callbacks must not touch ui */
    if (pl.theme_watching)
        portico_window_theme__unwatch_backend();
    if (pl.a11y_prefs_watching)
        portico_window_a11y_prefs__unwatch_backend();
    if (pl.a11y_running) {
        portico_window_a11y_shutdown();
        pl.a11y_running = false;
        pl.a11y_fd = -1;
    }
    if (pl.wakeup_fd >= 0) {
        wp_transfer_stop(&pl);
        portico_window_fd_close_record(pl.wakeup_fd, WINDOW_FD_WAKEUP);
        pl.wakeup_fd = -1;
    }
    /* Key-repeat timer: disarmed by the loop exit already (no key events
     * arrive anymore); just close the fd. */
    if (pl.repeat_fd >= 0) {
        portico_window_fd_close_record(pl.repeat_fd, WINDOW_FD_REPEAT);
        pl.repeat_fd = -1;
    }
    wp_disconnect(&pl);

    portico_window_process_report();
    wp_pace_trace_dump(trace_path, pl.pace_trace, present_trace, pl.presentation_clock_id);
    if (trace_fd >= 0)
        close(trace_fd);
    free(present_trace);
    free(pl.pace_trace);
    return rc;
}
