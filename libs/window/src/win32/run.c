/* Native Win32 event loop. The application borrows HINSTANCE and HWND
 * through the surface descriptor for the lifetime of an attachment.
 */

#include "win32/internal.h"
#include <limits.h>
#include <wchar.h>

/* portico_window_set_cursor / portico_window_* are public, context-free APIs; they reach
 * the active app's platform through thread-local storage. Set at the
 * top of portico_window_run_win32, cleared before teardown. Documented as
 * thread-affine: callers must drive them from the portico_window_run thread. */
static thread_local w32_platform *g_active_pl = nullptr;

w32_platform *w32_active_platform(void) {
    return g_active_pl;
}

/* Theme watcher callback: invoked on the window main thread (from the WndProc
 * via win32/theme.c's notify hook) when the system colour scheme flips. */
static void w32_on_color_scheme_changed(portico_window_color_scheme scheme, void *user) {
    w32_platform *pl = user;
    if (!pl || !pl->ui)
        return;
    portico_window__ui_set_color_scheme(pl->ui, scheme);
    pl->animation_frame_requested = true;
}

/* Accessibility-preference watcher callback (ADR-0075): delivered from the
 * WndProc's WM_SETTINGCHANGE via win32/a11y_prefs.c's notify hook — already
 * on the window main thread. Applies the OS accessibility preferences to
 * ui directly (ui is headless and cannot see them itself). */
static void w32_on_a11y_prefs(const portico_window_a11y_prefs *prefs, void *user) {
    w32_platform *pl = user;
    if (!pl || !pl->ui)
        return;
    portico_window__ui_set_a11y_prefs(pl->ui, prefs);
    /* Force a frame so the new preferences reach the screen even while the
     * loop is idle-parked. */
    pl->animation_frame_requested = true;
}

/* UTF-8 -> freshly allocated NUL-terminated WCHAR (NULL on failure).
 * Caller frees with free(). */
static WCHAR *w32_wide_from_utf8(const char *utf8) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    if (n <= 0)
        return nullptr;
    WCHAR *w = malloc((size_t)n * sizeof *w);
    if (!w)
        return nullptr;
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, n);
    return w;
}

/* ------------------------------------------------------------------ */
/*  Clipboard (CF_UNICODETEXT) — bridges portico_ui_clipboard to Win32        */
/* ------------------------------------------------------------------ */

/* portico_ui_clipboard.set_text — publish `utf8` as the system clipboard text. */
static void clip_set_text(const char *utf8, size_t len, void *user) {
    w32_platform *pl = user;
    if (!utf8 || !len || len > INT_MAX)
        return;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, (int)len, nullptr, 0);
    if (wlen <= 0)
        return;
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, ((SIZE_T)wlen + 1) * sizeof(WCHAR));
    if (!hg)
        return;
    WCHAR *dst = GlobalLock(hg);
    if (!dst) {
        GlobalFree(hg);
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, utf8, (int)len, dst, wlen);
    dst[wlen] = L'\0';
    GlobalUnlock(hg);

    if (!OpenClipboard(pl->hwnd)) {
        GlobalFree(hg);
        return;
    }
    EmptyClipboard();
    /* On success the system owns the handle; on failure we still do. */
    if (!SetClipboardData(CF_UNICODETEXT, hg))
        GlobalFree(hg);
    CloseClipboard();
}

/* Keep the payload in the owned callback queue. It drains before UI teardown
 * even when the window closes before the next message pump. */
static void clip_deliver(void *user) {
    char *text = user;
    w32_platform *pl = w32_active_platform();
    if (pl && pl->ui)
        portico_window__ui_paste(pl->ui, text, strlen(text));
    free(text);
}

static void clip_request_text(void *user) {
    w32_platform *pl = user;
    if (!OpenClipboard(pl->hwnd))
        return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const WCHAR *w = h ? GlobalLock(h) : nullptr;
    char *text = nullptr;
    if (w) {
        const WCHAR *end = wmemchr(w, L'\0', GlobalSize(h) / sizeof *w);
        if (end && end > w && end - w <= INT_MAX) {
            int count = (int)(end - w);
            int n = WideCharToMultiByte(CP_UTF8, 0, w, count, nullptr, 0, nullptr, nullptr);
            if (n > 0)
                text = malloc((size_t)n + 1);
            if (text) {
                if (WideCharToMultiByte(CP_UTF8, 0, w, count, text, n, nullptr, nullptr) == n)
                    text[n] = '\0';
                else {
                    free(text);
                    text = nullptr;
                }
            }
        }
        GlobalUnlock(h);
    }
    CloseClipboard();
    if (text && portico_window_platform_wakeup_post(clip_deliver, text) != 0)
        free(text);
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
    if (in->scroll_pixels_x != 0.0f || in->scroll_pixels_y != 0.0f)
        fprintf(stderr, "[raw] scroll pixels dx=%.2f dy=%.2f\n", in->scroll_pixels_x,
                in->scroll_pixels_y);
    for (uint32_t k = 0; k < in->key_count; k++)
        fprintf(stderr, "[raw] key %d %s%s\n", in->keys[k].key,
                in->keys[k].pressed ? "down" : "up  ", in->keys[k].repeat ? " (repeat)" : "");
}

/* ------------------------------------------------------------------ */
/*  Message pump + frame pacing                                        */
/* ------------------------------------------------------------------ */

/* Thread messages can disappear into nested dialog or drag loops. Only
 * the owning pump consumes this event, and the queue owns every payload. */
void w32_wakeup_kick(void *user) {
    w32_platform *pl = user;
    SetEvent(pl->wake_event);
}

/* Sent messages can run inside PeekMessage even when it returns no
 * queued message. Preserve that wake and distinguish a failed wait. */
static bool pump_events(w32_platform *pl, DWORD timeout_ms, bool *woke) {
    const DWORD result = MsgWaitForMultipleObjectsEx(1, &pl->wake_event, timeout_ms, QS_ALLINPUT,
                                                     MWMO_INPUTAVAILABLE);
    if (result == WAIT_FAILED)
        return false;
    *woke = result != WAIT_TIMEOUT;
    if (result == WAIT_OBJECT_0)
        portico_window_platform_wakeup_drain();
    MSG msg;
    while (pl->running && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        *woke = true;
        if (msg.message == WM_QUIT) {
            pl->running = false;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return true;
}

/* A final Present or ResizeBuffers can synchronously contact the HWND.
 * Service sent messages until the worker exits. Leave queued application
 * work alone until the normal close-and-drain step. */
static bool join_presenter(HANDLE worker) {
    DWORD result;
    while ((result = MsgWaitForMultipleObjectsEx(1, &worker, INFINITE, QS_SENDMESSAGE,
                                                 MWMO_INPUTAVAILABLE)) == WAIT_OBJECT_0 + 1) {
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
    if (result == WAIT_OBJECT_0)
        return true;
    /* Even on a wait error the worker still borrows the stack and HWND. */
    WaitForSingleObject(worker, INFINITE);
    return false;
}

/* Query display refresh rate via DWM composition timing and Win32 Monitor APIs (ADR-0122). */
int64_t w32_query_refresh_ns(HWND hwnd) {
    if (hwnd) {
        DWM_TIMING_INFO timing = {.cbSize = sizeof(DWM_TIMING_INFO)};
        if (SUCCEEDED(DwmGetCompositionTimingInfo(hwnd, &timing)) &&
            timing.rateRefresh.uiDenominator > 0 && timing.rateRefresh.uiNumerator > 0) {
            return (int64_t)(1000000000ULL * (uint64_t)timing.rateRefresh.uiDenominator /
                             (uint64_t)timing.rateRefresh.uiNumerator);
        }
        HMONITOR hmon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFOEXW mi = {.cbSize = sizeof(mi)};
        if (GetMonitorInfoW(hmon, (LPMONITORINFO)&mi)) {
            DEVMODEW dm = {.dmSize = sizeof(dm)};
            if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) &&
                dm.dmDisplayFrequency > 1)
                return 1000000000LL / (int64_t)dm.dmDisplayFrequency;
        }
    }
    DEVMODEW dm = {.dmSize = sizeof(dm)};
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
        return 1000000000LL / (int64_t)dm.dmDisplayFrequency;
    return PORTICO_WINDOW_PACE_DEFAULT_REFRESH_NS;
}

/* ------------------------------------------------------------------ */
/*  Run                                                                */
/* ------------------------------------------------------------------ */

static int w32_start_drag(const char *text, size_t len, uint32_t actions, void *user) {
    (void)user;
    portico_window_dnd_source src = {
        .actions = actions,
        .static_text = text,
        .static_text_len = len,
    };
    return portico_window_dnd_start(&src);
}

static void w32_drain_input(w32_platform *pl, portico_window_input *in, float dt, bool log) {
    const portico_window_point size = {(float)pl->width, (float)pl->height};
    portico_window_input_drain(&pl->acc, in, size, dt);
    if (log)
        log_raw(in);
}

static portico_window_surface w32_surface(const w32_platform *pl) {
    return (portico_window_surface){
        .kind = PORTICO_WINDOW_SURFACE_WIN32,
        .display = pl->hinstance,
        .window = pl->hwnd,
        .width = pl->pixel_width,
        .height = pl->pixel_height,
        .scale = pl->scale,
    };
}

/* Choose the restore rectangle once on the actual monitor, before output
 * attachment or ShowWindow. CW_USEDEFAULT provided the shell's suggestion. */
static bool initial_placement(w32_platform *pl, UINT dpi, DWORD style, DWORD exstyle) {
    MONITORINFO mi = {.cbSize = sizeof mi};
    RECT suggested, frame = {};
    if (!GetWindowRect(pl->hwnd, &suggested) ||
        !GetMonitorInfoW(MonitorFromWindow(pl->hwnd, MONITOR_DEFAULTTONEAREST), &mi))
        return false;
    if (!pl->client_frame && !AdjustWindowRectExForDpi(&frame, style, FALSE, exstyle, dpi))
        return false;
    const RECT work = mi.rcWork;
    const w32_span x =
        w32_initial_span((w32_span){work.left, work.right - work.left},
                         (w32_span){suggested.left, suggested.right - suggested.left},
                         pl->width * (double)pl->scale + frame.right - frame.left);
    const w32_span y = w32_initial_span((w32_span){work.top, work.bottom - work.top},
                                        (w32_span){suggested.top, suggested.bottom - suggested.top},
                                        pl->height * (double)pl->scale + frame.bottom - frame.top);
    return SetWindowPos(pl->hwnd, nullptr, x.origin, y.origin, x.size, y.size,
                        SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED) != FALSE;
}

int portico_window_run_win32(const portico_window_opts *cfg) {
    const portico_window_ui_host *ui = cfg->ui;
    bool attached = false;
    int rc = 1; /* pessimistic; set to 0 only on success */

    w32_platform pl = {
        .running = true,
        .client_frame = cfg->client_side_decorations,
        .width = cfg->width > 0 ? cfg->width : 960,
        .height = cfg->height > 0 ? cfg->height : 720,
        .scale = 1.0f,
        .acc = {.cx = -100000.0, .cy = -100000.0}, /* outside until first move */
    };

    /* Publish `pl` as the active app instance so the context-free
     * portico_window_set_cursor() / portico_window_*() can reach it. Cleared on the way
     * out (success or fail). */
    g_active_pl = &pl;
    w32_cursor_begin();

    pl.ole_initialized = SUCCEEDED(OleInitialize(nullptr));

    w32_drop_target_impl drop_target = w32_drop_target(&pl);

    /* Per-monitor DPI awareness must be opted into before any window exists
     * (a process manifest would be stronger still, but window is a library and
     * cannot ship one for the host). Failure on pre-1607 Windows is ignored:
     * the app simply stays system-DPI-scaled by DWM. */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    /* Bind process identity (taskbar grouping, jump lists, SMTC / toast
     * attribution) before creating the first top-level window (ADR-0008). */
    if (cfg->app_id && cfg->app_id[0]) {
        WCHAR *app_id_w = w32_wide_from_utf8(cfg->app_id);
        if (app_id_w) {
            (void)SetCurrentProcessExplicitAppUserModelID(app_id_w);
            free(app_id_w);
        }
    }

    pl.hinstance = GetModuleHandleW(nullptr);
    pl.wake_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!pl.wake_event)
        goto fail;
    portico_window_platform_wakeup_set_kick(w32_wakeup_kick, &pl);

    /* --- Window class + window ------------------------------------- */
    WNDCLASSEXW wc = {
        .cbSize = sizeof wc,
        .style = CS_HREDRAW | CS_VREDRAW,
        .lpfnWndProc = w32_wnd_proc,
        .hInstance = pl.hinstance,
        /* The host may embed a group icon at resource 1. LoadIconW returns
         * a shared handle, or nullptr to retain the default system icon. */
        .hIcon = LoadIconW(pl.hinstance, MAKEINTRESOURCEW(1)),
        .hCursor = LoadCursorW(nullptr, IDC_ARROW),
        .hbrBackground = nullptr, /* no GDI background: WM_ERASEBKGND returns 1 */
        .lpszClassName = PORTICO_WINDOW_WNDCLASS_NAME,
    };
    (void)RegisterClassExW(&wc); /* ERROR_CLASS_ALREADY_EXISTS is fine */

    /* Initial scale: the system DPI (primary display). If the window lands
     * on a different-DPI monitor it is corrected right after creation. */
    UINT sys_dpi = GetDpiForSystem();
    if (sys_dpi == 0)
        sys_dpi = 96;
    pl.scale = (float)sys_dpi / 96.0f;

    const DWORD style = WS_OVERLAPPEDWINDOW;
    const DWORD exstyle = WS_EX_APPWINDOW; /* guarantee a taskbar button */
    WCHAR *title_w = w32_wide_from_utf8(cfg->title ? cfg->title : "window");
    pl.hwnd = CreateWindowExW(exstyle, PORTICO_WINDOW_WNDCLASS_NAME, title_w ? title_w : L"window",
                              style, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                              nullptr, nullptr, pl.hinstance, &pl);
    free(title_w);
    if (!pl.hwnd) {
        fprintf(stderr, "CreateWindowExW failed (%lu)\n", GetLastError());
        goto fail;
    }

    if (pl.ole_initialized)
        pl.drop_registered = SUCCEEDED(RegisterDragDrop(pl.hwnd, (IDropTarget *)&drop_target));

    /* The window may have been created on a monitor whose DPI differs from
     * the system DPI: re-derive the scale and resize the window so the
     * client area keeps the host-requested logical size. */
    UINT wnd_dpi = GetDpiForWindow(pl.hwnd);
    if (wnd_dpi == 0)
        wnd_dpi = sys_dpi;
    pl.scale = (float)wnd_dpi / 96.0f;
    if (pl.client_frame) {
        /* Keep the DWM shadow and native window style. The client owns the
         * full area, including the topmost scanline. */
        const MARGINS glass = {.cyTopHeight = 1};
        DwmExtendFrameIntoClientArea(pl.hwnd, &glass);
    }
    if (!initial_placement(&pl, wnd_dpi, style, exstyle))
        goto fail;

    w32_sync_client(&pl, pl.hwnd);
    if (!pl.pixel_width || !pl.pixel_height)
        goto fail;
    const portico_window_surface surface = w32_surface(&pl);
    float ui_scale = surface.scale;
    const portico_window_ui_services services = {
        .clipboard_set_text = clip_set_text,
        .clipboard_request_text = clip_request_text,
        .start_drag = w32_start_drag,
        .user = &pl,
    };
    if (output_attach(cfg, &surface, &services,
                      cfg->dark || portico_window_system_prefers_dark()) != PORTICO_WINDOW_OK)
        goto fail;
    attached = true;
    pl.ui = ui;
    portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_RESUMED);

    w32_present_context pctx = {.pl = &pl, .cfg = cfg};
    if (output_threaded(cfg)) {
        pl.present_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!pl.present_event)
            goto fail;
        atomic_init(&pl.presenter_result, PORTICO_WINDOW_OK);
        atomic_init(&pl.presenter_running, true);
        pl.present_thread =
            CreateThread(nullptr, 0, win32_presenter_thread_main, &pctx, 0, nullptr);
        if (!pl.present_thread) {
            CloseHandle(pl.present_event);
            goto fail;
        }
        pl.has_presenter_thread = true;
    }
    ShowWindow(pl.hwnd, SW_SHOW);

    portico_window_pacer pacer;
    portico_window_pacer_init(&pacer);
    pl.refresh_ns = w32_query_refresh_ns(pl.hwnd);
    portico_window_pacer_set_refresh(&pacer, pl.refresh_ns);

    bool surface_needs_paint = true;
    bool quiesced = false;
    long long wait_ns = 0;
    long long last_sim_ns = 0;
    double prev_cx = pl.acc.cx, prev_cy = pl.acc.cy;
    const bool has_host_content = output_content(cfg);
    const bool frame_only = output_frame_only(cfg);

    /* Live colour-scheme watching: only when not forcing dark. On Win32 the
     * change signal (WM_SETTINGCHANGE) already arrives on this thread, so
     * the watcher is registration-only (win32/theme.c); the callback flips
     * the ui theme in place and the next frame renders the new palette.
     * The backend registers on its reserved internal slot
     * (theme_watch_internal.h), never the host's public watch slot. */
    pl.theme_watching = false;
    if (!cfg->dark)
        pl.theme_watching =
            (portico_window_theme__watch_backend(w32_on_color_scheme_changed, &pl) == 0);

    /* Accessibility preferences (ADR-0075): apply the OS's reduced-motion /
     * high-contrast / text-scale preferences to ui at startup, then watch
     * via WM_SETTINGCHANGE (backend slot, a11y_prefs_internal.h). Applied
     * unconditionally — accessibility is not opt-in. */
    {
        portico_window_a11y_prefs prefs = portico_window_a11y_prefs_query();
        portico_window__ui_set_a11y_prefs(ui, &prefs);
    }
    pl.a11y_prefs_watching =
        (portico_window_a11y_prefs__watch_backend(w32_on_a11y_prefs, &pl) == 0);

    pl.a11y_running = (portico_window_a11y_init() == 0);

    while (pl.running) {
        /* Sleep (inside MsgWaitForMultipleObjectsEx) until the next frame
         * deadline, or wake immediately on incoming messages. The poll budget
         * is governed by portico_window_pacer (ADR-0122) and is `>= 1 ns` whenever
         * active, preventing busy polling. */
        const DWORD POLL_CAP_MS = 200;
        DWORD timeout_ms;
        if (pl.minimized)
            timeout_ms = INFINITE;
        else if (pl.resized || pl.force_paint)
            timeout_ms = 0;
        else if (quiesced)
            timeout_ms = INFINITE;
        else if (wait_ns <= 0)
            timeout_ms = 0;
        else {
            long long ms = wait_ns / 1000000LL;
            if (ms < 1)
                ms = 1;
            if (ms > POLL_CAP_MS)
                ms = POLL_CAP_MS;
            timeout_ms = (DWORD)ms;
        }
        if (!pl.minimized && pl.wake_deadline_ns > 0) {
            const int64_t wait_ns = timeout_ms == INFINITE ? -1 : (int64_t)timeout_ms * 1000000LL;
            const int64_t clamped_ms = portico_window_wake_ns_to_ms_ceil(
                portico_window_wake_clamp(pl.wake_deadline_ns, portico_window_now_ns(), wait_ns));
            timeout_ms = clamped_ms < 0 ? INFINITE : (DWORD)clamped_ms;
        }
        bool woke_on_event;
        if (!pump_events(&pl, timeout_ms, &woke_on_event))
            goto fail;
        if (pl.has_presenter_thread) {
            const portico_window_result result = atomic_exchange_explicit(
                &pl.presenter_result, PORTICO_WINDOW_OK, memory_order_acquire);
            if (result == PORTICO_WINDOW_RETRY || result == PORTICO_WINDOW_OUTDATED)
                surface_needs_paint = true;
            else if (result != PORTICO_WINDOW_OK)
                goto fail;
        }
        if (!pl.running)
            break;
        if (pl.minimized)
            continue;

        long long now = portico_window_now_ns();
        const bool host_wake_due = portico_window_wake_take_due(&pl.wake_deadline_ns, now);
        const bool input_changed = portico_window_input_changed(&pl.acc, &prev_cx, &prev_cy);
        const bool input_held = portico_window_input_held(&pl.acc);

        /* Quiescent fast-path: when completely idle with no pending events or
         * input, evaluate idle pacer tick and sleep until external message. */
        if (quiesced && !pl.resized && !pl.force_paint && !surface_needs_paint && !input_held &&
            !input_changed && !woke_on_event && !host_wake_due && !pl.animation_frame_requested) {
            portico_window_pace_inputs idle_in = {
                .now_ns = now,
                .refresh_ns = pl.refresh_ns,
                .have_pulse_source = false,
                .time_source = PORTICO_WINDOW_TIME_WALL,
                .has_host_content = has_host_content,
            };
            portico_window_pace_decision idle_d = portico_window_pacer_tick(&pacer, &idle_in);
            quiesced = (idle_d.action == PORTICO_WINDOW_PACE_QUIESCE);
            wait_ns = idle_d.wait_timeout_ns;
            continue;
        }

        bool host_animating = pl.animation_frame_requested;
        pl.animation_frame_requested = false;

        if (ui_scale != pl.scale) {
            ui_scale = pl.scale;
            w32_apply_cursor(portico_window_cursor_current());
            portico_window__ui_set_scale(ui, ui_scale);
        }
        const bool resized_this_frame = pl.resized;
        pl.resized = false;

        /* Simulation clock (INV-PACE-04): evaluate animation and physics on
         * predictable display refresh intervals rather than execution noise. */
        long long sim_ns = now;
        float dt = (float)((double)(pl.refresh_ns > 0 ? pl.refresh_ns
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
            w32_drain_input(&pl, &in, dt, cfg->log_raw);
            portico_window__ui_frame(ui, &in, &pl.ui_frame);
        }

        /* Push the live semantic tree to the UI Automation bridge only when
         * the UI tree actually changed (ADR-0103). */
        if (pl.a11y_running && ui && (pl.ui_frame.damaged || resized_this_frame))
            (void)portico_window_a11y_update(ui);

        /* Keep the IME composition/candidate windows glued to the caret
         * while a composition is active (the caret moves as text commits). */
        if (pl.ime_composing)
            w32_ime_update_position(&pl);

        portico_window_cursor_follow(pl.ui_frame.cursor);

        /* A WM_PAINT since the last frame (restore, DWM composition change):
         * the swapchain contents may be stale even when ui sees no damage,
         * so latch a repaint like a resize would. */
        if (pl.force_paint) {
            pl.force_paint = false;
            surface_needs_paint = true;
        }

        const portico_window_frame_policy policy =
            portico_window_take_frame_policy(&pl.frame_policy);

        /* Host callbacks can synchronously change the client rectangle.
         * Never publish the previous layout with the new surface extent. */
        if (!pl.running || pl.minimized || pl.resized)
            continue;

        /* Cadence evaluation via portico_window_pacer (ADR-0122). */
        bool chrome_damaged = pl.ui_frame.damaged;
        bool surface_forced = resized_this_frame || surface_needs_paint;

        /* Include any request_animation_frame() raised inside build() so the
         * pacer never quiesces on the very frame the host asked to stay active. */
        if (pl.animation_frame_requested) {
            host_animating = true;
            pl.animation_frame_requested = false;
        }

        portico_window_pace_inputs pace_in = {
            .now_ns = now,
            .refresh_ns = pl.refresh_ns,
            .have_pulse_source = false,
            .time_source = PORTICO_WINDOW_TIME_WALL,
            .input_held = input_held,
            .host_animating = host_animating,
            .input_changed = input_changed,
            .frame_policy = policy,
            .has_host_content = has_host_content,
            .chrome_damaged = chrome_damaged,
            .caret_ticking = pl.ui_frame.caret_ticking,
            .surface_needs_paint = surface_forced,
            .ui_animating = pl.ui_frame.animating,
        };

        portico_window_pace_decision d = portico_window_pacer_tick(&pacer, &pace_in);
        quiesced = (d.action == PORTICO_WINDOW_PACE_QUIESCE);
        wait_ns = d.wait_timeout_ns;

        if (d.action == PORTICO_WINDOW_PACE_PAINT) {
            surface_needs_paint = true;

            if (frame_only) {
                last_sim_ns = sim_ns;
                w32_drain_input(&pl, &in, dt, cfg->log_raw);
            }
            const portico_window_ticket ticket = {
                .surface = w32_surface(&pl),
                .width = pl.width,
                .height = pl.height,
                .clear_color = pl.ui_frame.clear_color,
                .forced = surface_forced,
            };
            if (!output_publish(cfg, &ticket))
                goto fail;
            if (pl.has_presenter_thread) {
                SetEvent(pl.present_event);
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
            /* A resize or chrome change can arrive between two timer ticks.
             * Its one-frame flags are drained already. Keep the debt until
             * output_publish accepts a frame with the current geometry. */
            surface_needs_paint = true;
        }

        if (quiesced) {
            portico_window__ui_quiesce(ui);
        }
    }

    rc = 0; /* success — fall through to the unified cleanup below */

    /* --- Cleanup (shared by the success path and every `goto fail`) --- */
fail:
    /* A pending post may unblock the worker. Stop admitting jobs and
     * drain accepted ones while the attachment and wake event are live. */
    portico_window_platform_wakeup_close();
    if (pl.has_presenter_thread) {
        atomic_store_explicit(&pl.presenter_running, false, memory_order_release);
        SetEvent(pl.present_event);
        if (!join_presenter(pl.present_thread))
            rc = 1;
        CloseHandle(pl.present_thread);
        CloseHandle(pl.present_event);
        const portico_window_result result =
            atomic_load_explicit(&pl.presenter_result, memory_order_acquire);
        if (result != PORTICO_WINDOW_OK && result != PORTICO_WINDOW_RETRY &&
            result != PORTICO_WINDOW_OUTDATED)
            rc = 1;
    }
    if (pl.wake_event)
        CloseHandle(pl.wake_event);
    if (attached) {
        portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_PAUSED);
        if (output_detach(cfg) != PORTICO_WINDOW_OK)
            rc = 1;
    }
    output_shutdown(cfg);
    /* Stop publishing this w32_platform to the context-free APIs — any host
     * call after this returns is a no-op rather than a use-after-free. */
    if (pl.cursor_inside && portico_window_cursor_current().shape == PORTICO_WINDOW_CURSOR_HIDDEN)
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    portico_window_cursor_end();
    g_active_pl = nullptr;

    pl.ui = nullptr; /* after this, queued main-thread callbacks must not touch ui */
    /* The Win32 theme watcher holds no thread or handle; unwatch just drops
     * the backend's internal registration (the host's public watch, if any,
     * is untouched). */
    if (pl.theme_watching)
        portico_window_theme__unwatch_backend();
    if (pl.a11y_prefs_watching)
        portico_window_a11y_prefs__unwatch_backend();
    if (pl.a11y_running)
        portico_window_a11y_shutdown();
    if (pl.hwnd) {
        if (pl.drop_registered)
            RevokeDragDrop(pl.hwnd);
        DestroyWindow(pl.hwnd);
    }
    free(pl.frame.drag);
    if (pl.ole_initialized)
        OleUninitialize();
    return rc;
}
