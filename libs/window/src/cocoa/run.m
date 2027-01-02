/* Cocoa event loop. The application borrows the view's CAMetalLayer
 * for the lifetime of an attachment.
 * Pointer and keyboard events are folded into one portico_window_input per
 * frame (ADR-0029).
 *
 * Compiled with ARC (see the darwin branch in libs/window/meson.build).
 *
 * ============================================================================
 *  UNVERIFIED ASSUMPTIONS (written on Linux without an Apple SDK; each needs
 *  on-hardware confirmation — see the task report):
 * ============================================================================
 *  1. nextEventMatchingMask:untilDate:inMode:dequeue: in NSDefaultRunLoopMode
 *     is our only wait primitive. Cross-thread wakeups use a posted
 *     NSEventTypeApplicationDefined event (postEvent:atStart: is documented
 *     by Apple as safe to call from any thread) instead of the
 *     CFRunLoopPerformBlock recipe in platform_wakeup.h: a PerformBlock
 *     scheduled on the main run loop would run during the wait but would NOT
 *     make nextEventMatchingMask return, so in the fully-idle state
 *     (distantFuture deadline) the frame loop would never wake to apply the
 *     posted change. The posted event both wakes the wait and gives the
 *     dispatch site a place to call portico_window_platform_wakeup_drain(). Semantics
 *     match the header contract (kick wakes the loop; drain runs queued
 *     callbacks on the loop thread).
 *  2. NSTextInputContext.handleEvent: drives the IME synchronously: it
 *     invokes our NSTextInputClient callbacks (insertText: / setMarkedText:…)
 *     before returning. keyDown: always forwards the ui key event unless a
 *     composition was active (the IME owns the key stream then), and skips
 *     manual text generation only when insertText: already delivered the
 *     text for that key — so a plain letter is both a ui key event and
 *     ui text, exactly like the Wayland backend.
 *  3. A layer-backed (wantsLayer=YES + makeBackingLayer) flipped view gets
 *     correct presentation orientation on the CAMetalLayer (AppKit marks the
 *     backing layer's contents as flipped). If the frame presents upside down
 *     on hardware, drop isFlipped and flip input Y coordinates manually instead.
 *  4. Key ids come from the shared keymap (platform_keymap.h, ADR-0202):
 *     named keys by hardware key code (kVK_*), every other key by
 *     charactersByApplyingModifiers:0 — the unmodified character, the same
 *     input Wayland's level-0 keysym and Win32's MAPVK_VK_TO_CHAR supply.
 *  5. firstRectForCharacterRange:actualRange: returns screen coordinates via
 *     convertRect:toView:nil + convertRectToScreen:, which already account
 *     for the flipped view — no manual screen-height flip is applied.
 *  6. activateIgnoringOtherApps: (deprecated in macOS 14) still works; the
 *     14+ replacement (activateWithOptions:) would need an SDK-conditional
 *     call site. No menu bar is created: without an .app bundle the app is
 *     usable but Cmd+Q / Cmd+W key equivalents do nothing.
 *  7. Minimum supported runtime is macOS 10.15 (charactersByApplyingModifiers:;
 *     NSApplication.effectiveAppearance, NSTextInputClient as used here,
 *     clock_gettime).
 *  8. During a live window resize AppKit runs its own modal tracking loop;
 *     our frame loop stalls and the existing CAMetalLayer drawable is
 *     stretched until the drag ends (windowDidResize: re-fits the
 *     swapchain). This matches the simplest GLFW-style behaviour.
 *  9. cfg->app_id is unused on macOS (the bundle owns the app identity).
 */

#include "cocoa/internal.h"

/* ApplicationDefined event subtypes (NSEvent.subtype is a short — keep the
 * constants small positive integers). */
static const NSInteger kIrisEventSubtypeWakeup = 0x4952; /* 'IR' — wakeup seam */
static const NSInteger kIrisEventSubtypePaste = 0x4950;  /* 'IP' — clipboard   */

@implementation PorticoWindowPlatform
@end

/* portico_window_set_cursor is a public, context-free API; it reaches the active
 * app's platform through this single static pointer. Set at the top of
 * portico_window_run_cocoa, cleared at exit. Documented as thread-affine:
 * callers must drive it from the same thread that runs portico_window_run. */
static PorticoWindowPlatform *g_active_pl = nil;

PorticoWindowPlatform *cocoa_active_platform(void) {
    return g_active_pl;
}

/* ------------------------------------------------------------------ */
/*  Clipboard (NSPasteboard) — bridges portico_ui_clipboard to the pasteboard  */
/* ------------------------------------------------------------------ */

/* portico_ui_clipboard.set_text — replace the general pasteboard's string. */
static void clip_set_text(const char *utf8, size_t len, void *user) {
    (void)user;
    @autoreleasepool {
        if (!utf8)
            return;
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        NSString *s = [[NSString alloc] initWithBytes:utf8
                                               length:len
                                             encoding:NSUTF8StringEncoding];
        if (s)
            [pb setString:s forType:NSPasteboardTypeString];
    }
}

static void post_app_defined(NSInteger subtype) {
    if (!NSApp)
        return;
    /* +otherEventWithType:… with a nil context is the documented way to
     * synthesize an ApplicationDefined event; windowNumber 0 is fine — we
     * intercept the event in the loop before sendEvent: would route it. */
    NSEvent *ev = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                     location:NSZeroPoint
                                modifierFlags:0
                                    timestamp:0
                                 windowNumber:0
                                      context:nil
                                      subtype:subtype
                                        data1:0
                                        data2:0];
    if (ev)
        [NSApp postEvent:ev atStart:NO];
}

/* portico_ui_clipboard.request_text — snapshot the pasteboard now, deliver later.
 * The ui contract is asynchronous ("answered later by the host calling
 * portico_ui_paste"): ui calls request_text from inside a build callback, and
 * portico_ui_paste must not re-enter ui mid-build, so the text is delivered
 * through a posted ApplicationDefined event handled at the top of the next
 * loop iteration, outside any portico_ui_begin/end pair. */
static void clip_request_text(void *user) {
    PorticoWindowPlatform *pl = (__bridge PorticoWindowPlatform *)user;
    @autoreleasepool {
        NSString *s = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
        if (!s)
            return;
        pl->pending_paste = s;
        post_app_defined(kIrisEventSubtypePaste);
    }
}

static void deliver_paste(PorticoWindowPlatform *pl) {
    if (!pl->pending_paste)
        return;
    NSString *s = pl->pending_paste;
    pl->pending_paste = nil;
    if (!pl->ui)
        return;
    const char *utf8 = [s UTF8String];
    if (utf8)
        portico_window__ui_paste(pl->ui, utf8, strlen(utf8));
}

/* Diagnostics go to stderr, never stdout: a consumer's stdout may be an
 * IPC wire. */
static void log_raw(const portico_window_input *in) {
    static const char *names[PORTICO_WINDOW_BUTTON_COUNT] = {"left", "right", "middle", "back",
                                                             "forward"};
    for (int b = 0; b < PORTICO_WINDOW_BUTTON_COUNT; b++) {
        if (in->mouse_pressed[b])
            fprintf(stderr, "[raw] mouse press   %s\n", names[b]);
        if (in->mouse_released[b])
            fprintf(stderr, "[raw] mouse release %s\n", names[b]);
    }
    if (in->scroll_x != 0.0f || in->scroll_y != 0.0f)
        fprintf(stderr, "[raw] scroll dx=%.2f dy=%.2f\n", in->scroll_x, in->scroll_y);
    for (uint32_t k = 0; k < in->key_count; k++)
        fprintf(stderr, "[raw] key %d %s%s\n", in->keys[k].key,
                in->keys[k].pressed ? "down" : "up  ", in->keys[k].repeat ? " (repeat)" : "");
}

static void cocoa_drain_input(PorticoWindowPlatform *pl, portico_window_input *in, float dt,
                              bool log) {
    const portico_window_point size = {(float)pl->width, (float)pl->height};
    portico_window_input_drain(&pl->acc, in, size, dt);
    if (log)
        log_raw(in);
}

/* Query display refresh rate via Cocoa / CoreGraphics / ProMotion (ADR-0122). */
int64_t cocoa_query_refresh_ns(NSWindow *window) {
    NSScreen *screen = window ? [window screen] : [NSScreen mainScreen];
    if (!screen)
        screen = [NSScreen mainScreen];
    if (screen) {
        /* ProMotion / 120 Hz displays report through maximumFramesPerSecond on
         * macOS 12+. @available, not respondsToSelector:, so the compiler's
         * availability check (-Werror=unguarded-availability-new) sees the
         * guard; older systems fall through to the display mode below. */
        if (@available(macOS 12.0, *)) {
            NSInteger max_fps = [screen maximumFramesPerSecond];
            if (max_fps > 1)
                return 1000000000LL / (int64_t)max_fps;
        }
        NSDictionary *desc = [screen deviceDescription];
        NSNumber *screen_num = [desc objectForKey:@"NSScreenNumber"];
        if (screen_num) {
            CGDirectDisplayID display_id = (CGDirectDisplayID)[screen_num unsignedIntValue];
            CGDisplayModeRef mode = CGDisplayCopyDisplayMode(display_id);
            if (mode) {
                double hz = CGDisplayModeGetRefreshRate(mode);
                CGDisplayModeRelease(mode);
                if (hz > 1.0)
                    return 1000000000LL / (int64_t)(hz + 0.5);
            }
        }
    }
    return PORTICO_WINDOW_PACE_DEFAULT_REFRESH_NS;
}

/* ------------------------------------------------------------------ */
/*  Cross-thread wakeup seam (platform_wakeup.h)                        */
/* ------------------------------------------------------------------ */

/* Kick for the wakeup seam: safe to call from any thread (posting NSEvents
 * from secondary threads is documented), never blocks, and makes the
 * loop's nextEventMatchingMask: wait return the posted ApplicationDefined
 * event; the dispatch site then runs portico_window_platform_wakeup_drain() on the
 * loop thread. The header's literal CFRunLoopPerformBlock recipe is not
 * used — see the header comment at the top of this file for the rationale. */
void cocoa_wakeup_kick(void *user) {
    (void)user;
    @autoreleasepool {
        post_app_defined(kIrisEventSubtypeWakeup);
    }
}

/* ------------------------------------------------------------------ */
/*  Theme watcher callback (window/theme.h live watching)                 */
/* ------------------------------------------------------------------ */

/* Invoked on the window main thread (KVO on NSApp.effectiveAppearance fires
 * on the main thread; cocoa/theme.m guarantees main-thread delivery). */
static void on_color_scheme_changed(portico_window_color_scheme scheme, void *user) {
    PorticoWindowPlatform *pl = (__bridge PorticoWindowPlatform *)user;
    if (!pl || !pl->ui)
        return;
    portico_window__ui_set_color_scheme(pl->ui, scheme);
    pl->animation_frame_requested = true;
}

/* Accessibility-preference watcher callback (ADR-0075): delivered on the
 * window main thread by the NSWorkspace accessibility-display-options
 * notification (cocoa/a11y_prefs.m). Applies the OS accessibility
 * preferences to ui directly (ui is headless and cannot see them). */
static void on_a11y_prefs(const portico_window_a11y_prefs *prefs, void *user) {
    PorticoWindowPlatform *pl = (__bridge PorticoWindowPlatform *)user;
    if (!pl || !pl->ui)
        return;
    portico_window__ui_set_a11y_prefs(pl->ui, prefs);
    /* Force a frame so the new preferences reach the screen even while the
     * loop is idle-parked. */
    pl->animation_frame_requested = true;
}

/* Drawable size in *device* pixels: view bounds × backing scale. */
static void view_physical_size(PorticoWindowPlatform *pl, uint32_t *out_w, uint32_t *out_h) {
    NSRect backing = [pl->view convertRectToBacking:[pl->view bounds]];
    uint32_t w = backing.size.width > 1.0 ? (uint32_t)backing.size.width : 1;
    uint32_t h = backing.size.height > 1.0 ? (uint32_t)backing.size.height : 1;
    *out_w = w;
    *out_h = h;
}

/* ------------------------------------------------------------------ */
/*  Run                                                                */
/* ------------------------------------------------------------------ */

static int cocoa_start_drag(const char *text, size_t len, uint32_t actions, void *user) {
    (void)user;
    portico_window_dnd_source src = {
        .actions = actions,
        .static_text = text,
        .static_text_len = len,
    };
    return portico_window_dnd_start(&src);
}

int portico_window_run_cocoa(const portico_window_opts *cfg) {
    /* All resources declared up front (and every ObjC strong local nil-
     * initialized) so a single `fail:` cleanup block runs on every exit
     * path; under ARC a goto may not jump over a declaration with an
     * initializer, hence the declaration block here. */
    const portico_window_ui_host *ui = cfg->ui;
    bool attached = false;
    bool wakeup_registered = false;
    int rc = 1; /* pessimistic; set to 0 only on success */

    PorticoWindowPlatform *pl = nil;
    NSWindow *window = nil;
    PorticoWindowView *view = nil;
    PorticoWindowDelegate *win_delegate = nil;
    cocoa_present_context pctx = {};

    @autoreleasepool {
        pl = [PorticoWindowPlatform new];
        pl->running = true;
        pl->width = cfg->width > 0 ? cfg->width : 960;
        pl->height = cfg->height > 0 ? cfg->height : 720;
        pl->scale = 1.0f;
        pl->pending_scale = 0.0f;
        pl->acc.cx = pl->acc.cy = -100000.0;

        /* Publish `pl` as the active app instance so the context-free
         * portico_window_set_cursor() can reach it. Cleared on the way out (success
         * or fail). */
        g_active_pl = pl;

        /* --- NSApplication + window --------------------------------- */
        [NSApplication sharedApplication];
        cocoa_cursor_begin(pl);
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        /* finishLaunching is once-per-process; guard so a second
         * portico_window_run in the same process does not re-post it. */
        static bool did_finish_launching = false;
        if (!did_finish_launching) {
            [NSApp finishLaunching];
            did_finish_launching = true;
        }

        /* Cross-thread wakeup seam: register the kick before anything
         * (the theme watcher) can post through it; unregistered on the
         * teardown path. The kick posts an ApplicationDefined event —
         * see the header comment for why not CFRunLoopPerformBlock. */
        portico_window_platform_wakeup_set_kick(cocoa_wakeup_kick, (__bridge void *)pl);
        wakeup_registered = true;

        window = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(0, 0, pl->width, pl->height)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (!window) {
            fprintf(stderr, "NSWindow creation failed\n");
            goto fail;
        }
        [window setReleasedWhenClosed:NO]; /* ARC owns the lifetime */
        [window setTitle:cfg->title ? [NSString stringWithUTF8String:cfg->title] : @"window"];
        /* cfg->app_id is unused on macOS — the bundle owns the identity. */

        view = [[PorticoWindowView alloc] initWithFrame:NSMakeRect(0, 0, pl->width, pl->height)
                                               platform:pl];
        if (!view) {
            fprintf(stderr, "PorticoWindowView creation failed\n");
            goto fail;
        }
        [window setContentView:view];
        win_delegate = [[PorticoWindowDelegate alloc] initWithPlatform:pl];
        [window setDelegate:win_delegate];

        pl->window = window;
        pl->view = view;
        pl->win_delegate = win_delegate;

        [window makeKeyAndOrderFront:nil];
        [window makeFirstResponder:view];
        [NSApp activateIgnoringOtherApps:YES];

        CGFloat factor = [window backingScaleFactor];
        pl->scale = factor > 0.0 ? (float)factor : 1.0f;
        pl->pending_scale = pl->scale;
        portico_window_emit_scale(pl->scale);
        [view porticoUpdateMetalLayer];

        if (![view.layer isKindOfClass:[CAMetalLayer class]]) {
            fprintf(stderr, "view backing layer is not CAMetalLayer\n");
            goto fail;
        }

        portico_window_surface surface = {
            .kind = PORTICO_WINDOW_SURFACE_COCOA,
            .window = (__bridge void *)view.layer,
            .scale = pl->scale,
        };
        view_physical_size(pl, &surface.width, &surface.height);
        const portico_window_ui_services services = {
            .clipboard_set_text = clip_set_text,
            .clipboard_request_text = clip_request_text,
            .start_drag = cocoa_start_drag,
            .user = (__bridge void *)pl,
        };
        if (output_attach(cfg, &surface, &services,
                          cfg->dark || portico_window_system_prefers_dark()) != PORTICO_WINDOW_OK)
            goto fail;
        attached = true;
        pl->ui = ui;
        portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_RESUMED);

        pctx.pl = pl;
        pctx.cfg = cfg;
        if (output_threaded(cfg)) {
            pl->present_sem = dispatch_semaphore_create(0);
            atomic_init(&pl->presenter_result, PORTICO_WINDOW_OK);
            atomic_init(&pl->presenter_running, true);
            if (!pl->present_sem || pthread_create(&pl->present_thread, nullptr,
                                                   cocoa_presenter_thread_main, &pctx) != 0)
                goto fail;
            pl->has_presenter_thread = true;
        }
        portico_window_pacer pacer;
        portico_window_pacer_init(&pacer);
        pl->refresh_ns = cocoa_query_refresh_ns(pl->window);
        portico_window_pacer_set_refresh(&pacer, pl->refresh_ns);

        bool surface_needs_paint = true;
        bool quiesced = false;
        long long wait_ns = 0;
        long long last_sim_ns = 0;
        double prev_cx = pl->acc.cx, prev_cy = pl->acc.cy;
        const bool has_host_content = output_content(cfg);
        const bool frame_only = output_frame_only(cfg);

        /* Live colour-scheme watching: only when not forcing dark. The KVO
         * callback fires on this thread and updates the ui theme in place
         * — the next frame renders with the new palette. -1 means the
         * watcher could not register — degrade to the startup-only query.
         * The backend registers on its reserved internal slot
         * (theme_watch_internal.h), never the host's public watch slot. */
        pl->theme_watching = false;
        if (!cfg->dark)
            pl->theme_watching = (portico_window_theme__watch_backend(on_color_scheme_changed,
                                                                      (__bridge void *)pl) == 0);

        /* Accessibility preferences (ADR-0075): apply the OS's
         * reduced-motion / high-contrast / text-scale preferences to ui
         * at startup, then watch via NSWorkspace's accessibility-display
         * options notification (backend slot, a11y_prefs_internal.h).
         * Applied unconditionally — accessibility is not opt-in. */
        {
            portico_window_a11y_prefs prefs = portico_window_a11y_prefs_query();
            portico_window__ui_set_a11y_prefs(ui, &prefs);
        }
        pl->a11y_prefs_watching =
            (portico_window_a11y_prefs__watch_backend(on_a11y_prefs, (__bridge void *)pl) == 0);

        /* Accessibility bridge: the darwin build ships a11y_stub.c, so this
         * is inert today; the call sites stay so a future NSAccessibility
         * bridge drops in without backend changes. Fail-soft. */
        pl->a11y_running = (portico_window_a11y_init() == 0);

        while (pl->running) {
            @autoreleasepool {
                /* Wait until the next frame deadline, or wake immediately on incoming
                 * events. The poll budget is governed by portico_window_pacer (ADR-0122) and is
                 * `>= 1 ns` whenever active, preventing busy polling. */
                /* -1 = wait indefinitely (quiesced), 0 = overdue, else ns. */
                const int64_t base_wait_ns = quiesced ? -1 : (wait_ns <= 0 ? 0 : wait_ns);
                const int64_t until_ns = portico_window_wake_clamp(
                    pl->wake_deadline_ns, portico_window_now_ns(), base_wait_ns);
                NSDate *until;
                if (until_ns < 0)
                    until = [NSDate distantFuture];
                else if (until_ns == 0)
                    until = nil; /* overdue: poll without blocking */
                else
                    until = [NSDate dateWithTimeIntervalSinceNow:(double)until_ns * 1e-9];

                NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                    untilDate:until
                                                       inMode:NSDefaultRunLoopMode
                                                      dequeue:YES];
                bool woke_on_event = (event != nil);

                /* Drain the event burst without blocking so one frame folds
                 * all pending input (same shape as dispatch_pending on
                 * Wayland). Our own ApplicationDefined events are consumed
                 * here; everything else goes through the normal AppKit
                 * dispatch. */
                while (event) {
                    if ([event type] == NSEventTypeApplicationDefined &&
                        [event subtype] == kIrisEventSubtypeWakeup) {
                        portico_window_platform_wakeup_drain();
                    } else if ([event type] == NSEventTypeApplicationDefined &&
                               [event subtype] == kIrisEventSubtypePaste) {
                        deliver_paste(pl);
                    } else {
                        [NSApp sendEvent:event];
                    }
                    event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                               untilDate:nil
                                                  inMode:NSDefaultRunLoopMode
                                                 dequeue:YES];
                }
                [NSApp updateWindows];
                if (pl->has_presenter_thread) {
                    const portico_window_result result = atomic_exchange_explicit(
                        &pl->presenter_result, PORTICO_WINDOW_OK, memory_order_acquire);
                    if (result == PORTICO_WINDOW_RETRY || result == PORTICO_WINDOW_OUTDATED)
                        surface_needs_paint = true;
                    else if (result != PORTICO_WINDOW_OK)
                        goto fail;
                }
                if (!pl->running)
                    break;

                long long now = portico_window_now_ns();
                const bool host_wake_due = portico_window_wake_take_due(&pl->wake_deadline_ns, now);
                const bool input_changed =
                    portico_window_input_changed(&pl->acc, &prev_cx, &prev_cy);
                const bool input_held = portico_window_input_held(&pl->acc);

                /* Quiescent fast-path: when completely idle with no pending events or
                 * input, evaluate idle pacer tick and sleep until external event. */
                if (quiesced && !surface_needs_paint && !input_held && !input_changed &&
                    !woke_on_event && !host_wake_due && !pl->animation_frame_requested) {
                    portico_window_pace_inputs idle_in = {
                        .now_ns = now,
                        .refresh_ns = pl->refresh_ns,
                        .have_pulse_source = false,
                        .time_source = PORTICO_WINDOW_TIME_WALL,
                        .has_host_content = has_host_content,
                    };
                    portico_window_pace_decision idle_d =
                        portico_window_pacer_tick(&pacer, &idle_in);
                    quiesced = (idle_d.action == PORTICO_WINDOW_PACE_QUIESCE);
                    wait_ns = idle_d.wait_timeout_ns;
                    continue;
                }

                bool host_animating = pl->animation_frame_requested;
                pl->animation_frame_requested = false;

                bool resized_this_frame = false;
                if (pl->pending_scale > 0.0f && pl->pending_scale != pl->scale) {
                    pl->scale = pl->pending_scale;
                    portico_window_emit_scale(pl->scale);
                    portico_window__ui_set_scale(ui, pl->scale);
                    pl->resized = true;
                }
                if (pl->resized) {
                    view_physical_size(pl, &surface.width, &surface.height);
                    surface.scale = pl->scale;
                    pl->resized = false;
                    resized_this_frame = true;
                }

                /* Simulation clock (INV-PACE-04): evaluate animation and physics on
                 * predictable display refresh intervals rather than execution noise. */
                long long sim_ns = now;
                float dt =
                    (float)((double)(pl->refresh_ns > 0 ? pl->refresh_ns
                                                        : PORTICO_WINDOW_PACE_DEFAULT_REFRESH_NS) *
                            1e-9);
                if (last_sim_ns > 0 && sim_ns > last_sim_ns) {
                    dt = (float)((double)(sim_ns - last_sim_ns) * 1e-9);
                    if (dt > 0.25f)
                        dt = 0.25f;
                }
                portico_window_input in;
                if (!frame_only) {
                    last_sim_ns = sim_ns;
                    cocoa_drain_input(pl, &in, dt, cfg->log_raw);
                }
                portico_window__ui_frame(ui, frame_only ? nullptr : &in, &pl->ui_frame);

                /* Push the live semantic tree to the NSAccessibility bridge only
                 * when the UI tree actually changed (ADR-0103). */
                if (pl->a11y_running && ui && (pl->ui_frame.damaged || resized_this_frame))
                    (void)portico_window_a11y_update(ui);

                portico_window_cursor_follow(pl->ui_frame.cursor);

                /* Cadence evaluation via portico_window_pacer (ADR-0122). */
                bool chrome_damaged = pl->ui_frame.damaged;
                bool surface_forced = resized_this_frame || surface_needs_paint;

                /* Include any request_animation_frame() raised inside build() so the
                 * pacer never quiesces on the very frame the host asked to stay active. */
                if (pl->animation_frame_requested) {
                    host_animating = true;
                    pl->animation_frame_requested = false;
                }

                portico_window_pace_inputs pace_in = {
                    .now_ns = now,
                    .refresh_ns = pl->refresh_ns,
                    .have_pulse_source = false,
                    .time_source = PORTICO_WINDOW_TIME_WALL,
                    .input_held = input_held,
                    .input_changed = input_changed,
                    .host_animating = host_animating,
                    .frame_policy = portico_window_take_frame_policy(&pl->frame_policy),
                    .has_host_content = has_host_content,
                    .chrome_damaged = chrome_damaged,
                    .caret_ticking = pl->ui_frame.caret_ticking,
                    .surface_needs_paint = surface_forced,
                    .ui_animating = pl->ui_frame.animating,
                };

                portico_window_pace_decision d = portico_window_pacer_tick(&pacer, &pace_in);
                quiesced = (d.action == PORTICO_WINDOW_PACE_QUIESCE);
                wait_ns = d.wait_timeout_ns;

                if (d.action == PORTICO_WINDOW_PACE_PAINT) {
                    surface_needs_paint = true;

                    if (frame_only) {
                        last_sim_ns = sim_ns;
                        cocoa_drain_input(pl, &in, dt, cfg->log_raw);
                    }
                    const portico_window_ticket ticket = {
                        .surface = surface,
                        .width = pl->width,
                        .height = pl->height,
                        .clear_color = pl->ui_frame.clear_color,
                        .forced = surface_forced,
                    };
                    if (!output_publish(cfg, &ticket))
                        goto fail;
                    if (pl->has_presenter_thread) {
                        dispatch_semaphore_signal(pl->present_sem);
                    } else {
                        const portico_window_result result =
                            output_draw(cfg, output_claim(cfg, &ticket), &in, nullptr, nullptr);
                        if (result == PORTICO_WINDOW_RETRY || result == PORTICO_WINDOW_OUTDATED)
                            continue;
                        if (result != PORTICO_WINDOW_OK)
                            goto fail;
                    }
                    surface_needs_paint = false;
                } else if (d.paint_deferred) {
                    /* Keep one-frame input, resize and damage invalidations
                     * pending until the timer permits a real paint. */
                    surface_needs_paint = true;
                }

                if (quiesced) {
                    portico_window__ui_quiesce(ui);
                }
            } /* @autoreleasepool (loop iteration) */
        }

        rc = 0; /* success — fall through to the unified cleanup below */

        /* --- Cleanup (shared by the success path and every goto fail) --- */
    fail:
        /* Stop decoupled presenter thread before teardown (ADR-0124, INV-THREAD-04) */
        if (pl->has_presenter_thread) {
            atomic_store_explicit(&pl->presenter_running, false, memory_order_release);
            dispatch_semaphore_signal(pl->present_sem);
            pthread_join(pl->present_thread, nullptr);
            const portico_window_result result =
                atomic_load_explicit(&pl->presenter_result, memory_order_acquire);
            if (result != PORTICO_WINDOW_OK && result != PORTICO_WINDOW_RETRY &&
                result != PORTICO_WINDOW_OUTDATED)
                rc = 1;
        }
        if (wakeup_registered)
            portico_window_platform_wakeup_close();
        if (attached) {
            portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_PAUSED);
            if (output_detach(cfg) != PORTICO_WINDOW_OK)
                rc = 1;
        }
        output_shutdown(cfg);
        /* Stop publishing this platform to the context-free APIs — any host
         * call after this returns is a no-op rather than a use-after-free. */
        if (pl->cursor_inside)
            [[NSCursor arrowCursor] set];
        portico_window_cursor_end();
        g_active_pl = nil;

        pl->ui = nullptr; /* after this, queued main-thread callbacks must not touch ui */
        if (pl->theme_watching)
            portico_window_theme__unwatch_backend();
        if (pl->a11y_prefs_watching)
            portico_window_a11y_prefs__unwatch_backend();
        if (pl->a11y_running)
            portico_window_a11y_shutdown();
        /* AppKit side: detach delegate/back-pointers first so no late
         * callback can touch torn-down state, then close the window. ARC
         * releases the NS objects when the strong locals go out of scope. */
        pl->ui = nullptr;
        pl->pending_paste = nil;
        if (view)
            view->_platform = nil;
        if (window) {
            [window setDelegate:nil];
            [window close];
        }
    } /* @autoreleasepool (function) */
    return rc;
}
