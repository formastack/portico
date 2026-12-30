/* Wayland frame grants, surface commits and presentation thread. */
#include "wayland/internal.h"

static int64_t wp_thread_cpu_ns(void) {
    struct timespec t = {};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0)
        return -1;
    return (int64_t)t.tv_sec * INT64_C(1000000000) + t.tv_nsec;
}

/* Stage `g` (buffer scale, viewport source and destination, opaque region) as pending
 * wl_surface state. Caller holds surface_mutex when one exists, and calls this
 * only immediately before the commit of a buffer `g` describes (or to restore
 * the attached buffer's geometry before a buffer-less commit). Re-staging an
 * unchanged geometry sends nothing. */
static void wp_stage_surface_geometry(wp_platform *pl, const portico_window_surface_geometry *g) {
    if (!pl->surface || (pl->has_geometry_pending &&
                         portico_window_surface_geometry_equal(&pl->geometry_pending, g)))
        return;
    wl_surface_set_buffer_scale(pl->surface, g->buffer_scale);
    if (pl->viewport) {
        /* Source coordinates follow buffer scale. Crops use scale 1 so
         * their dimensions are exactly the pixels the renderer drew. */
        if (portico_window_surface_geometry_cropped(g)) {
            wp_viewport_set_source(pl->viewport, 0, 0, wl_fixed_from_int((int)g->content_w),
                                   wl_fixed_from_int((int)g->content_h));
        } else if (pl->has_geometry_pending &&
                   portico_window_surface_geometry_cropped(&pl->geometry_pending)) {
            const wl_fixed_t unset = wl_fixed_from_int(-1);
            wp_viewport_set_source(pl->viewport, unset, unset, unset, unset);
        }
        /* -1, -1 unsets the destination: an integer-scaled buffer maps 1:1. */
        wp_viewport_set_destination(pl->viewport, g->viewport ? g->logical_w : -1,
                                    g->viewport ? g->logical_h : -1);
    }
    if (pl->compositor) {
        struct wl_region *region = wl_compositor_create_region(pl->compositor);
        if (region) {
            wl_region_add(region, 0, 0, g->logical_w, g->logical_h);
            wl_surface_set_opaque_region(pl->surface, region);
            wl_region_destroy(region);
        }
    }
    pl->geometry_pending = *g;
    pl->has_geometry_pending = true;
}

/* Stage the matching geometry and acknowledgement immediately before
 * the buffer owner commits. Only the owner supplies damage. */
typedef struct wp_commit_context {
    wp_platform *pl;
    const portico_window_ticket *ticket;
    wp_present_times *times;
    portico_window_surface_geometry geometry;
    int64_t cpu;
} wp_commit_context;

static void wp_begin_commit(void *user, uint32_t width, uint32_t height) {
    wp_commit_context *ctx = user;
    wp_platform *pl = ctx->pl;
    const portico_window_ticket *t = ctx->ticket;
    ctx->cpu = ctx->times ? wp_thread_cpu_ns() : -1;
    const portico_window_surface_geometry want = portico_window_surface_geometry_for(
        t->width, t->height, t->surface.scale, t->fractional_viewport);
    ctx->geometry = t->crop_to_surface && pl->viewport
                        ? portico_window_surface_geometry_crop(want, width, height)
                        : portico_window_surface_geometry_reconcile(want, width, height);
    if (pl->has_surface_mutex) {
        int64_t start = ctx->times ? portico_window_now_ns() : 0;
        pthread_mutex_lock(&pl->surface_mutex);
        if (ctx->times)
            ctx->times->surface_lock_ns = portico_window_now_ns() - start;
    }
    /* WSI may have consumed pending state even if it returns an error. */
    pl->abortable_feedback = 0;
    wp_stage_surface_geometry(pl, &ctx->geometry);
    wp_ack_frame(pl, t->configure);
}
static void wp_end_commit(void *user, bool committed) {
    wp_commit_context *ctx = user;
    wp_platform *pl = ctx->pl;
    if (committed) {
        if (ctx->ticket->pulse_token)
            wp_pulse_committed(&pl->watchdog, ctx->ticket->pulse_token, portico_window_now_ns());
        pl->ack_pending_commit = false;
        pl->geometry_committed = ctx->geometry;
        pl->has_geometry_committed = true;
    }
    if (pl->has_surface_mutex) {
        pthread_mutex_unlock(&pl->surface_mutex);
        if (atomic_exchange_explicit(&pl->surface_waiter, false, memory_order_acq_rel))
            wp_wakeup_kick(pl);
    }
    if (ctx->times) {
        int64_t end = wp_thread_cpu_ns();
        ctx->times->thread_cpu_ns = ctx->cpu >= 0 && end >= ctx->cpu ? end - ctx->cpu : -1;
    }
}
portico_window_result wp_draw(wp_present_context *ctx, const portico_window_ticket *ticket,
                              const portico_window_input *input, wp_pace_trace *trace) {
    if (!ticket)
        return PORTICO_WINDOW_FAILED;
    wp_present_times times = {};
    wp_commit_context state = {.pl = ctx->pl, .ticket = ticket, .times = trace ? &times : nullptr};
    const portico_window_commit commit = {
        .user = &state, .begin = wp_begin_commit, .end = wp_end_commit};
    int64_t start = trace ? portico_window_now_ns() : 0;
    portico_window_timing timing = {
        .acquired = start, .recorded = start, .submitted = start, .resize_ns = -1};
    if (trace)
        wp_pace_trace_add(trace, (wp_pace_trace_sample){.event = WP_PACE_TRACE_ACQUIRE,
                                                        .now_ns = start,
                                                        .pulse_token = ticket->pulse_token});
    portico_window_result r =
        output_draw(ctx->cfg, ticket, input, &commit, trace ? &timing : nullptr);
    if (trace) {
        times.queue_lock_ns = timing.queue_lock_ns;
        times.wsi_ns = timing.wsi_ns;
        const int64_t now = portico_window_now_ns();
        const wp_pace_trace_sample sample = {
            .event = WP_PACE_TRACE_PRESENT,
            .now_ns = now,
            .pulse_token = ticket->pulse_token,
            .present = {.acquire_ns = timing.acquired - start,
                        .resize_ns = timing.resize_ns,
                        .record_ns = timing.recorded - timing.acquired,
                        .submit_ns = timing.submitted - timing.recorded,
                        .present_ns = now - timing.submitted,
                        .times = times,
                        .host_record_ns = timing.host_record_ns,
                        .generation = ticket->configure.generation,
                        .width = state.geometry.content_w,
                        .height = state.geometry.content_h,
                        .backing_width = state.geometry.buffer_w,
                        .backing_height = state.geometry.buffer_h,
                        .result = r},
        };
        wp_pace_trace_add(trace, sample);
    }
    return r;
}
void wp_commit_without_buffer(wp_platform *pl) {
    pl->abortable_feedback = 0;
    if (pl->has_geometry_pending && pl->has_geometry_committed &&
        !portico_window_surface_geometry_equal(&pl->geometry_pending, &pl->geometry_committed))
        wp_stage_surface_geometry(pl, &pl->geometry_committed);
    wl_surface_commit(pl->surface);
}

/* ------------------------------------------------------------------ */
/*  Display pacing (ADR-0122)                                          */
/* ------------------------------------------------------------------ */

/* wl_surface.frame — the compositor granting us the next frame. This is the
 * clock the whole loop runs on: we do not decide when to draw, the display
 * does. Wayland leaves the callback timestamp's base unspecified. */
static void frame_cb_done(void *data, struct wl_callback *cb, uint32_t time) {
    wp_platform *pl = data;
    if (pl->pace_trace)
        wp_pace_trace_add(pl->pace_trace, (wp_pace_trace_sample){
                                              .event = WP_PACE_TRACE_CALLBACK,
                                              .now_ns = portico_window_now_ns(),
                                              .pulse_token = pl->pulse_token,
                                              .callback_ms = time,
                                          });
    pl->frame_cb_fired = true;
    pl->frame_cb_pending = false;
    pl->watchdog.deadline_ns = 0;
    pl->frame_cb_time_ns = (int64_t)time * 1000000LL;
    if (pl->frame_cb == cb)
        pl->frame_cb = nullptr;
    wl_callback_destroy(cb);
}
static const struct wl_callback_listener frame_cb_listener = {.done = frame_cb_done};

/* The pacer learns the refresh interval from feedback. Diagnostics preserve
 * the raw compositor timestamp and the advertised clock ID. */
static void feedback_presented(void *data, struct wp_presentation_feedback *fb, uint32_t tv_sec_hi,
                               uint32_t tv_sec_lo, uint32_t tv_nsec, uint32_t refresh,
                               uint32_t seq_hi, uint32_t seq_lo, uint32_t flags) {
    wp_platform *pl = data;
    const uint64_t token = wp_feedback_take(pl->pending_feedback, fb);
    if (pl->pace_trace)
        wp_pace_trace_add(pl->pace_trace,
                          (wp_pace_trace_sample){
                              .event = WP_PACE_TRACE_PRESENTED,
                              .now_ns = portico_window_now_ns(),
                              .pulse_token = token,
                              .presented =
                                  {
                                      .id = wl_proxy_get_id((struct wl_proxy *)fb),
                                      .flags = flags,
                                      .refresh_ns = refresh,
                                      .nanoseconds = tv_nsec,
                                      .seconds = ((uint64_t)tv_sec_hi << 32) | tv_sec_lo,
                                      .sequence = ((uint64_t)seq_hi << 32) | seq_lo,
                                  },
                          });
    if (refresh > 0)
        pl->refresh_ns = (int64_t)refresh;
    wp_presentation_feedback_destroy(fb);
}
static void feedback_discarded(void *data, struct wp_presentation_feedback *fb) {
    wp_platform *pl = data;
    const uint64_t token = wp_feedback_take(pl->pending_feedback, fb);
    if (pl->pace_trace)
        wp_pace_trace_add(pl->pace_trace, (wp_pace_trace_sample){
                                              .event = WP_PACE_TRACE_DISCARDED,
                                              .now_ns = portico_window_now_ns(),
                                              .pulse_token = token,
                                              .feedback_id = wl_proxy_get_id((struct wl_proxy *)fb),
                                          });
    wp_presentation_feedback_destroy(fb);
}
/* sync_output precedes presented/discarded for every feedback object, and the
 * compositor sends it unconditionally — even when the client never bound the
 * matching wl_output. libwayland aborts on the first event whose slot in the
 * listener table is NULL, so this stub is mandatory, not a refinement: without
 * it the client dies on its first presented frame. Which output presented is
 * not needed for pacing; the refresh interval rides on `presented` itself. */
static void feedback_sync_output(void *data, struct wp_presentation_feedback *fb,
                                 struct wl_output *output) {
    (void)data;
    (void)fb;
    (void)output;
}
static const struct wp_presentation_feedback_listener feedback_listener = {
    .sync_output = feedback_sync_output,
    .presented = feedback_presented,
    .discarded = feedback_discarded,
};

/* Subscribe to the next display grant. Must be called before the commit it
 * is meant to pace: the compositor answers a wl_surface.frame request only
 * once the surface has been committed, so a request with no following commit
 * would never fire and the pulse train would stall. */
void wp_request_pulse(wp_platform *pl) {
    if (pl->frame_cb_pending || !pl->surface)
        return;
    struct wl_callback *cb = wl_surface_frame(pl->surface);
    if (!cb)
        return;
    wl_callback_add_listener(cb, &frame_cb_listener, pl);
    pl->frame_cb = cb;
    pl->frame_cb_pending = true;
    wp_pulse_requested(&pl->watchdog, portico_window_now_ns());
    pl->pulse_token++;
    struct wp_presentation_feedback *fb =
        pl->presentation ? wp_presentation_feedback(pl->presentation, pl->surface) : nullptr;
    if (fb) {
        struct wp_presentation_feedback *old =
            wp_feedback_track(pl->pending_feedback, fb, pl->pulse_token);
        if (old)
            wp_presentation_feedback_destroy(old);
        wp_presentation_feedback_add_listener(fb, &feedback_listener, pl);
    }
    if (pl->pace_trace)
        wp_pace_trace_add(pl->pace_trace,
                          (wp_pace_trace_sample){
                              .event = WP_PACE_TRACE_REQUEST,
                              .now_ns = portico_window_now_ns(),
                              .pulse_token = pl->pulse_token,
                              .feedback_id = fb ? wl_proxy_get_id((struct wl_proxy *)fb) : 0,
                          });
}

/* Drop an outstanding grant (quiescence, teardown). The compositor will simply
 * never answer it; no protocol error. */
void wp_cancel_pulse(wp_platform *pl) {
    if (pl->frame_cb) {
        wl_callback_destroy(pl->frame_cb);
        pl->frame_cb = nullptr;
    }
    pl->frame_cb_pending = false;
    pl->watchdog.deadline_ns = 0;
}

void wp_arm_paint_pulse(wp_platform *pl, bool *pulse_from_paint) {
    if (pl->frame_cb_pending && !*pulse_from_paint)
        wp_cancel_pulse(pl);
    wp_request_pulse(pl);
    *pulse_from_paint = pl->frame_cb_pending;
}

/* Main-thread handling of a retry signalled by the presenter when a present fails
 * (e.g. SURFACE_LOST) so the wl_surface.frame grant that commit carried is not
 * left stranded. Only that exact grant is dropped, and only if no later packet
 * has committed it meanwhile (portico_window_pulse_abort_applies). */
void wp_abort_paint(wp_platform *pl, uint64_t aborted) {
    const uint64_t committed =
        atomic_load_explicit(&pl->watchdog.committed_token, memory_order_acquire);
    if (!portico_window_pulse_abort_applies(pl->frame_cb_pending, pl->pulse_token, aborted,
                                            committed))
        return;
    struct wp_presentation_feedback *fb =
        wp_feedback_abort(pl->pending_feedback, aborted, pl->abortable_feedback);
    if (fb)
        wp_presentation_feedback_destroy(fb);
    pl->abortable_feedback = 0;
    wp_cancel_pulse(pl);
}

void wp_presenter_on_present_aborted(wp_platform *pl) {
    if (!wp_try_surface(pl)) {
        /* A newer ticket is committing. Check its outcome before deciding
         * whether the aborted grant still needs to be cancelled. */
        atomic_store_explicit(&pl->presenter_retry, true, memory_order_release);
        return;
    }
    wp_abort_paint(pl, atomic_load_explicit(&pl->pulse_aborted_token, memory_order_acquire));
    pthread_mutex_unlock(&pl->surface_mutex);
}

static void retry_packet(wp_platform *pl, uint64_t token) {
    if (token)
        atomic_store_explicit(&pl->pulse_aborted_token, token, memory_order_release);
    atomic_store_explicit(&pl->presenter_retry, true, memory_order_release);
    wp_wakeup_kick(pl);
}

static void *wp_presenter_thread_main(void *arg) {
    wp_present_context *ctx = arg;
    wp_platform *pl = ctx->pl;
    wp_pace_trace *trace = ctx->trace;

#if defined(__linux__)
    /* Linux allows 15 bytes plus the terminator. */
    (void)pthread_setname_np(pthread_self(), "portico-present");
    /* Elevate presentation worker to realtime or high priority so display pacing
     * is not starved by background compilation or user-space compute tasks. */
    struct sched_param sp = {.sched_priority = 10};
    if (pthread_setschedparam(pthread_self(), SCHED_RR, &sp) != 0) {
        (void)setpriority(PRIO_PROCESS, 0, -10);
    }
#endif

    while (atomic_load_explicit(&pl->presenter_running, memory_order_acquire)) {
        /* Publication, a stalled grant recheck and shutdown post. Merged
         * publications and a recheck after a slow present can leave an
         * extra wake with no packet to claim. */
        if (sem_wait(&pl->present_sem) != 0) {
            if (errno == EINTR)
                continue;
            atomic_store_explicit(&pl->presenter_error, PORTICO_WINDOW_FAILED,
                                  memory_order_release);
            wp_wakeup_kick(pl);
            return nullptr;
        }

        if (!atomic_load_explicit(&pl->presenter_running, memory_order_acquire))
            break;

        /* Only this consumer can distinguish an empty mailbox from a
         * slow draw. A normal surplus wake after merging tickets is fine. */
        const uint64_t check =
            atomic_exchange_explicit(&pl->claim_recheck, 0, memory_order_acquire);
        const portico_window_ticket *pkt = output_claim(ctx->cfg, nullptr);
        if (!pkt) {
            if (check &&
                check > atomic_load_explicit(&pl->watchdog.committed_token, memory_order_acquire))
                retry_packet(pl, check);
            continue;
        }

        /* Drop superseded work only before acquiring a swapchain image.
         * Already acquired frames must finish on their original configure. */
        if (wp_frame_obsolete(pl, pkt->configure)) {
            retry_packet(pl, pkt->pulse_token);
            continue;
        }

        portico_window_result r = wp_draw(ctx, pkt, nullptr, trace);
        if (r == PORTICO_WINDOW_OK)
            continue;
        if (r == PORTICO_WINDOW_RETRY || r == PORTICO_WINDOW_OUTDATED) {
            retry_packet(pl, pkt->pulse_token);
        } else {
            atomic_store_explicit(&pl->presenter_error, r, memory_order_release);
            wp_wakeup_kick(pl);
            return nullptr;
        }
    }
    return nullptr;
}
void wp_presenter_start(wp_present_context *ctx) {
    wp_platform *pl = ctx->pl;
    const portico_window_opts *cfg = ctx->cfg;
    /* Fall back to synchronous delivery if a worker cannot be started. */
    if (output_threaded(cfg)) {
        if (pthread_mutex_init(&pl->surface_mutex, nullptr) == 0) {
            pl->has_surface_mutex = true;
            atomic_init(&pl->surface_waiter, false);
            atomic_init(&pl->presenter_running, true);
            atomic_init(&pl->presenter_retry, false);
            atomic_init(&pl->presenter_error, PORTICO_WINDOW_OK);
            atomic_init(&pl->claim_recheck, 0);
            atomic_init(&pl->pulse_aborted_token, 0);
            if (sem_init(&pl->present_sem, 0, 0) == 0) {
                if (pthread_create(&pl->present_thread, nullptr, wp_presenter_thread_main, ctx) ==
                    0)
                    pl->has_presenter_thread = true;
                else
                    sem_destroy(&pl->present_sem);
            }
            if (!pl->has_presenter_thread) {
                pthread_mutex_destroy(&pl->surface_mutex);
                pl->has_surface_mutex = false;
            }
        }
    }
}

bool wp_presenter_stop(wp_platform *pl) {
    bool ok = true;
    /* Finish using the host and wakeup fd before their owners tear down. */
    if (pl->has_presenter_thread) {
        atomic_store_explicit(&pl->presenter_running, false, memory_order_release);
        sem_post(&pl->present_sem);
        pthread_join(pl->present_thread, nullptr);
        if (atomic_load_explicit(&pl->presenter_error, memory_order_acquire) != PORTICO_WINDOW_OK)
            ok = false;
        sem_destroy(&pl->present_sem);
        pl->has_presenter_thread = false;
    }
    if (pl->has_surface_mutex) {
        pthread_mutex_destroy(&pl->surface_mutex);
        pl->has_surface_mutex = false;
    }
    return ok;
}
