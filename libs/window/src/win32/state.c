/* Win32 thread-affine window control and scheduling. */
#include "win32/internal.h"

/* Internal seam for win32/file_dialog.c: the common file dialogs take an
 * owner HWND so they stay modal to the app window. Not a public symbol. */
HWND portico_window_win32__dialog_owner(void) {
    return w32_active_platform() ? w32_active_platform()->hwnd : nullptr;
}

void portico_window_request_animation_frame_win32(void) {
    w32_platform *pl = w32_active_platform();
    if (pl)
        pl->animation_frame_requested = true;
}

void portico_window_schedule_wake_ms_win32(uint32_t delay_ms) {
    w32_platform *pl = w32_active_platform();
    if (!pl)
        return;
    pl->wake_deadline_ns =
        portico_window_wake_merge(pl->wake_deadline_ns, portico_window_now_ns(), delay_ms);
}

void portico_window_set_frame_policy_win32(portico_window_frame_policy policy) {
    w32_platform *pl = w32_active_platform();
    if (pl)
        pl->frame_policy = policy;
}

bool portico_window_get_native_surface_win32(portico_window_surface *out) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->hwnd)
        return false;
    *out = (portico_window_surface){
        .kind = PORTICO_WINDOW_SURFACE_WIN32,
        .display = pl->hinstance,
        .window = pl->hwnd,
        .width = pl->pixel_width,
        .height = pl->pixel_height,
        .scale = pl->scale,
    };
    return true;
}

/* All portico_window_* APIs operate on w32_active_platform() — the platform the active
 * portico_window_run call owns. They are documented as thread-affine to
 * portico_window_run and a no-op when no app is active. */

PORTICO_WINDOW_API void portico_window_minimize(void) {
    w32_platform *pl = w32_active_platform();
    if (pl && pl->hwnd)
        ShowWindow(pl->hwnd, SW_MINIMIZE);
}

PORTICO_WINDOW_API void portico_window_maximize(void) {
    w32_platform *pl = w32_active_platform();
    if (pl && pl->hwnd)
        ShowWindow(pl->hwnd, SW_MAXIMIZE);
}

PORTICO_WINDOW_API void portico_window_unmaximize(void) {
    w32_platform *pl = w32_active_platform();
    if (pl && pl->hwnd && !pl->fullscreen)
        ShowWindow(pl->hwnd, SW_RESTORE);
}

PORTICO_WINDOW_API void portico_window_fullscreen(void) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->hwnd || pl->fullscreen)
        return;
    pl->saved_style = GetWindowLongW(pl->hwnd, GWL_STYLE);
    pl->saved_ex_style = GetWindowLongW(pl->hwnd, GWL_EXSTYLE);
    pl->saved_placement.length = sizeof pl->saved_placement;
    GetWindowPlacement(pl->hwnd, &pl->saved_placement);

    MONITORINFO mi = {};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(pl->hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    pl->fullscreen = true;
    SetWindowLongW(pl->hwnd, GWL_STYLE, pl->saved_style & ~(DWORD)WS_OVERLAPPEDWINDOW);
    SetWindowLongW(pl->hwnd, GWL_EXSTYLE, pl->saved_ex_style & ~(DWORD)WS_EX_WINDOWEDGE);
    SetWindowPos(pl->hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                 mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                 SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
}

PORTICO_WINDOW_API void portico_window_unfullscreen(void) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->hwnd || !pl->fullscreen)
        return;
    pl->fullscreen = false;
    SetWindowLongW(pl->hwnd, GWL_STYLE, pl->saved_style);
    SetWindowLongW(pl->hwnd, GWL_EXSTYLE, pl->saved_ex_style);
    SetWindowPlacement(pl->hwnd, &pl->saved_placement); /* restores geometry + show state */
    SetWindowPos(pl->hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

PORTICO_WINDOW_API void portico_window_restore(void) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->hwnd)
        return;
    if (pl->fullscreen) {
        portico_window_unfullscreen();
        return;
    }
    ShowWindow(pl->hwnd, SW_RESTORE); /* un-minimises and un-maximises */
}

PORTICO_WINDOW_API void portico_window_focus(void) {
    w32_platform *pl = w32_active_platform();
    /* Best effort: Windows may only flash the taskbar button when the call
     * lacks a user activation — the same policy class as Wayland refusing
     * focus steals outright. */
    if (pl && pl->hwnd)
        SetForegroundWindow(pl->hwnd);
}

PORTICO_WINDOW_API void portico_window_close(void) {
    if (portico_window_headless__active()) {
        portico_window_headless__close();
        return;
    }
    w32_platform *pl = w32_active_platform();
    if (pl)
        pl->running = false;
}

PORTICO_WINDOW_API portico_window_state portico_window_get_state(void) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->hwnd || portico_window_headless__active())
        return (portico_window_state){};
    return (portico_window_state){
        .decoration =
            pl->client_frame ? PORTICO_WINDOW_DECORATION_CLIENT : PORTICO_WINDOW_DECORATION_NATIVE,
        .resizing = pl->resizing,
        .maximized = IsZoomed(pl->hwnd) != 0,
        .fullscreen = pl->fullscreen,
        .activated = GetActiveWindow() == pl->hwnd,
        .can_minimize = true,
        .can_maximize = true,
    };
}

PORTICO_WINDOW_API portico_window_frame_hints portico_window_get_frame_hints(void) {
    const portico_window_state state = portico_window_get_state();
    w32_platform *pl = w32_active_platform();
    return (portico_window_frame_hints){
        .suspended = pl && pl->minimized,
        .can_fullscreen = state.decoration != PORTICO_WINDOW_DECORATION_NONE,
        .can_show_window_menu =
            state.decoration == PORTICO_WINDOW_DECORATION_CLIENT && !state.fullscreen,
    };
}

PORTICO_WINDOW_API void
portico_window_set_caption_regions(const portico_window_set_caption_regions_opts *opts) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->client_frame || portico_window_headless__active())
        return;
    w32_frame *f = &pl->frame;
    f->drag_count = 0;
    f->maximize = (portico_window_rect){};
    f->resize_border = 0.0f;
    if (!opts || pl->fullscreen)
        return;
    f->maximize = opts->maximize;
    f->resize_border =
        (isfinite(opts->resize_border) && opts->resize_border > 0.0f) ? opts->resize_border : 0.0f;
    if (!opts->drag || !opts->drag_count || opts->drag_count > SIZE_MAX / sizeof *f->drag)
        return;
    const size_t bytes = opts->drag_count * sizeof *f->drag;
    if (opts->drag_count > f->drag_capacity) {
        portico_window_rect *next = realloc(f->drag, bytes);
        if (!next)
            return;
        f->drag = next;
        f->drag_capacity = opts->drag_count;
    }
    memcpy(f->drag, opts->drag, bytes);
    f->drag_count = opts->drag_count;
}

int w32_resize_hit(portico_window_resize_edge edge) {
    switch (edge) {
    case PORTICO_WINDOW_RESIZE_TOP:
        return HTTOP;
    case PORTICO_WINDOW_RESIZE_BOTTOM:
        return HTBOTTOM;
    case PORTICO_WINDOW_RESIZE_LEFT:
        return HTLEFT;
    case PORTICO_WINDOW_RESIZE_RIGHT:
        return HTRIGHT;
    case PORTICO_WINDOW_RESIZE_TOP_LEFT:
        return HTTOPLEFT;
    case PORTICO_WINDOW_RESIZE_TOP_RIGHT:
        return HTTOPRIGHT;
    case PORTICO_WINDOW_RESIZE_BOTTOM_LEFT:
        return HTBOTTOMLEFT;
    case PORTICO_WINDOW_RESIZE_BOTTOM_RIGHT:
        return HTBOTTOMRIGHT;
    default:
        return HTNOWHERE;
    }
}

/* Capture alone is insufficient. Chords and cancelled clicks must not
 * authorize unrelated requests or start multiple modal loops. */
static bool can_grab(w32_platform *pl, UINT message) {
    return pl && pl->hwnd && !pl->fullscreen && !portico_window_headless__active() &&
           pl->caption_press && pl->caption_press->message == message && !pl->caption_press->hit &&
           GetCapture() == pl->hwnd;
}

static void start_grab(w32_platform *pl, int hit) {
    POINT pt;
    if (!hit || !can_grab(pl, WM_LBUTTONDOWN) || !GetCursorPos(&pt))
        return;
    pl->caption_press->hit = hit;
    pl->caption_press->screen_point = MAKELPARAM(pt.x, pt.y);
}

PORTICO_WINDOW_API void portico_window_start_move(void) {
    start_grab(w32_active_platform(), HTCAPTION);
}

PORTICO_WINDOW_API void portico_window_start_resize(portico_window_resize_edge edge) {
    w32_platform *pl = w32_active_platform();
    if (pl && pl->client_frame && pl->hwnd && !IsZoomed(pl->hwnd))
        start_grab(pl, w32_resize_hit(edge));
}

PORTICO_WINDOW_API bool portico_window_show_window_menu(int32_t x, int32_t y) {
    w32_platform *pl = w32_active_platform();
    if (!can_grab(pl, WM_RBUTTONDOWN) || !pl->client_frame)
        return false;
    POINT pt = {lroundf((float)x * pl->scale), lroundf((float)y * pl->scale)};
    if (!ClientToScreen(pl->hwnd, &pt))
        return false;
    pl->caption_press->hit = HTCAPTION;
    pl->caption_press->screen_point = MAKELPARAM(pt.x, pt.y);
    return true;
}

PORTICO_WINDOW_API void portico_window_set_title(const char *title) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->hwnd || !title)
        return;
    int need = MultiByteToWideChar(CP_UTF8, 0, title, -1, nullptr, 0);
    if (need <= 0)
        return;
    wchar_t stack_buf[256];
    wchar_t *wbuf = (need <= 256) ? stack_buf : (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (!wbuf)
        return;
    if (MultiByteToWideChar(CP_UTF8, 0, title, -1, wbuf, need) > 0)
        SetWindowTextW(pl->hwnd, wbuf);
    if (wbuf != stack_buf)
        free(wbuf);
}

PORTICO_WINDOW_API void portico_window_set_min_size(const portico_window_set_min_size_opts *opts) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !opts)
        return;
    pl->min_w = opts->width;
    pl->min_h = opts->height;
}

PORTICO_WINDOW_API void portico_window_set_max_size(const portico_window_set_max_size_opts *opts) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !opts)
        return;
    pl->max_w = opts->width;
    pl->max_h = opts->height;
}

PORTICO_WINDOW_API bool portico_window_get_geometry(int32_t *out_width, int32_t *out_height) {
    if (portico_window_headless__active())
        return portico_window_headless__get_geometry(out_width, out_height);
    w32_platform *pl = w32_active_platform();
    if (!pl)
        return false;
    if (out_width)
        *out_width = pl->width;
    if (out_height)
        *out_height = pl->height;
    return true;
}
