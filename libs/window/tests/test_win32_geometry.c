/* Exercise synchronous DPI notifications without moving the user's pointer
 * or changing the system DPI. The HWND and its client rect are real. */
#define WIN32_LEAN_AND_MEAN
#include "optics_test.h"
#include <portico/window.h>
#include <windows.h>

typedef struct session {
    bool client_frame, checking_input;
    unsigned leaves, presses;
    unsigned frames, scales, resizes;
    float scale;
    int32_t width, height;
} session;

static portico_window_event_disposition observe(portico_window_event *ev, void *user) {
    session *s = user;
    if (s->checking_input && ev->type == PORTICO_WINDOW_EVENT_POINTER_LEAVE)
        ++s->leaves;
    if (s->checking_input && ev->type == PORTICO_WINDOW_EVENT_POINTER_BUTTON &&
        ev->button.pressed) {
        ++s->presses;
        if (ev->button.button == PORTICO_WINDOW_BUTTON_RIGHT) {
            OT_EXPECT(portico_window_show_window_menu(35, 30));
            OT_EXPECT(!portico_window_show_window_menu(35, 30));
            /* Cancel inside the callback. No posted gesture may survive. */
            OT_REQUIRE(ReleaseCapture());
        } else {
            OT_EXPECT(ev->button.button == PORTICO_WINDOW_BUTTON_LEFT);
            OT_EXPECT(!portico_window_show_window_menu(35, 30));
        }
    }
    if (ev->type == PORTICO_WINDOW_EVENT_SCALE) {
        ++s->scales;
        s->scale = ev->scale.scale;
    } else if (ev->type == PORTICO_WINDOW_EVENT_RESIZE) {
        ++s->resizes;
        OT_EXPECT(portico_window_get_geometry(&s->width, &s->height));
        OT_EXPECT((uint32_t)s->width == ev->resize.width);
        OT_EXPECT((uint32_t)s->height == ev->resize.height);
    }
    return PORTICO_WINDOW_EVENT_PASS;
}

static void change_dpi(session *s, HWND hwnd, UINT dpi, bool resize) {
    RECT r;
    OT_REQUIRE(GetWindowRect(hwnd, &r));
    if (resize) {
        r.right += 83;
        r.bottom += 49;
    }
    s->scales = s->resizes = 0;
    SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), (LPARAM)&r);
    OT_EXPECT(s->scales == 1 && s->scale == dpi / 96.0f);
    OT_REQUIRE(GetClientRect(hwnd, &r));
    OT_EXPECT(portico_window_get_geometry(&s->width, &s->height));
    OT_EXPECT(s->width == MulDiv(r.right, 96, (int)dpi));
    OT_EXPECT(s->height == MulDiv(r.bottom, 96, (int)dpi));
    OT_EXPECT(s->resizes <= 1);
    /* No duplicate events for the same actual size. WM_SIZE cannot carry
     * a full 32-bit client rectangle in lParam. */
    const unsigned count = s->resizes;
    SendMessageW(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(1, 2));
    OT_EXPECT(s->resizes == count);
}

static void check_limits(HWND hwnd) {
    portico_window_set_min_size(&(portico_window_set_min_size_opts){.width = 110});
    portico_window_set_max_size(&(portico_window_set_max_size_opts){.height = 500});
    MINMAXINFO info = {.ptMinTrackSize = {3, 4}, .ptMaxTrackSize = {5, 6}};
    SendMessageW(hwnd, WM_GETMINMAXINFO, 0, (LPARAM)&info);
    OT_EXPECT(info.ptMinTrackSize.x >= 110 && info.ptMinTrackSize.y == 4);
    OT_EXPECT(info.ptMaxTrackSize.x == 5 && info.ptMaxTrackSize.y >= 500);
    portico_window_set_min_size(&(portico_window_set_min_size_opts){});
    portico_window_set_max_size(&(portico_window_set_max_size_opts){});
}

static LRESULT hit(HWND hwnd, LONG x, LONG y) {
    POINT p = {x, y};
    OT_REQUIRE(ClientToScreen(hwnd, &p));
    return SendMessageW(hwnd, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y));
}

static DWORD WINAPI worker(void *unused) {
    (void)unused;
    portico_window_set_caption_regions(nullptr);
    return portico_window_get_state().decoration == PORTICO_WINDOW_DECORATION_NONE ? 0 : 1;
}

/* All input below is delivered before the next application frame. The
 * OS can send either a captured client release or a non-client release. */
static void check_maximize(HWND hwnd, float scale) {
    const portico_window_set_caption_regions_opts caption = {.maximize = {80, 20, 24, 24}};
    const LONG x = (LONG)(90 * scale), y = (LONG)(30 * scale);
    POINT point = {x, y};
    OT_REQUIRE(ClientToScreen(hwnd, &point));
    const LPARAM down = MAKELPARAM(point.x, point.y);
    const LPARAM up = MAKELPARAM(x, y);
    RECT initial, restored;
    OT_REQUIRE(GetWindowRect(hwnd, &initial));
    OT_EXPECT(!IsZoomed(hwnd));

    SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTMAXBUTTON, down);
    OT_EXPECT(GetCapture() == hwnd);
    OT_EXPECT(!portico_window_show_window_menu(35, 30));
    SendMessageW(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(0, 0));
    OT_EXPECT(!IsZoomed(hwnd) && GetCapture() != hwnd);

    SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTMAXBUTTON, down);
    SendMessageW(hwnd, WM_CANCELMODE, 0, 0);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, up);
    OT_EXPECT(!IsZoomed(hwnd) && GetCapture() != hwnd);

    SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTMAXBUTTON, down);
    portico_window_set_caption_regions(nullptr);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, up);
    OT_EXPECT(!IsZoomed(hwnd) && GetCapture() != hwnd);

    for (int round = 0; round < 2; ++round) {
        portico_window_set_caption_regions(&caption);
        SendMessageW(hwnd, WM_NCMOUSEMOVE, HTMAXBUTTON, down);
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTMAXBUTTON, down);
        SendMessageW(hwnd, WM_NCMOUSELEAVE, 0, 0);
        SendMessageW(hwnd, WM_LBUTTONUP, 0, up);
        OT_EXPECT(IsZoomed(hwnd) && portico_window_get_state().maximized);
        OT_EXPECT(GetCapture() != hwnd);
        OT_EXPECT(hit(hwnd, 0, 0) == HTCLIENT);
        MONITORINFO mi = {.cbSize = sizeof mi};
        OT_REQUIRE(GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi));
        RECT client;
        POINT origin = {};
        OT_REQUIRE(GetClientRect(hwnd, &client) && ClientToScreen(hwnd, &origin));
        OffsetRect(&client, origin.x, origin.y);
        OT_EXPECT(EqualRect(&client, &mi.rcWork));
        /* Exercise the oversized shell proposal even on a host that honored
         * the exact requested bounds in WM_GETMINMAXINFO. */
        RECT proposal = mi.rcWork;
        InflateRect(&proposal, 8, 8);
        NCCALCSIZE_PARAMS bounds = {.rgrc = {proposal}};
        SendMessageW(hwnd, WM_NCCALCSIZE, TRUE, (LPARAM)&bounds);
        OT_EXPECT(EqualRect(&bounds.rgrc[0], &mi.rcWork));
        SendMessageW(hwnd, WM_NCCALCSIZE, FALSE, (LPARAM)&proposal);
        OT_EXPECT(EqualRect(&proposal, &mi.rcWork));

        portico_window_set_caption_regions(&caption);
        point = (POINT){x, y};
        OT_REQUIRE(ClientToScreen(hwnd, &point));
        const LPARAM release = MAKELPARAM(point.x, point.y);
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTMAXBUTTON, release);
        SendMessageW(hwnd, WM_NCLBUTTONUP, HTMAXBUTTON, release);
        SendMessageW(hwnd, WM_LBUTTONUP, 0, up);
        OT_EXPECT(!IsZoomed(hwnd) && !portico_window_get_state().maximized);
        OT_EXPECT(GetCapture() != hwnd);
        OT_REQUIRE(GetWindowRect(hwnd, &restored));
        OT_EXPECT(EqualRect(&initial, &restored));
    }
}

static void check_caption(session *s, HWND hwnd, float scale) {
    const portico_window_frame_hints hints = portico_window_get_frame_hints();
    OT_EXPECT(hints.can_fullscreen && hints.can_show_window_menu);
    RECT outer, client;
    OT_REQUIRE(GetWindowRect(hwnd, &outer) && GetClientRect(hwnd, &client));
    OT_EXPECT(outer.right - outer.left == client.right);
    OT_EXPECT(outer.bottom - outer.top == client.bottom);
    OT_EXPECT(hit(hwnd, 0, 0) == HTTOPLEFT);
    OT_EXPECT(hit(hwnd, client.right - 1, client.bottom - 1) == HTBOTTOMRIGHT);
    portico_window_rect drag = {20, 20, 40, 25};
    portico_window_set_caption_regions(&(portico_window_set_caption_regions_opts){
        .drag = &drag, .drag_count = 1, .maximize = {80, 20, 24, 24}});
    drag.w = 0; /* The backend must own its copy. */
    const LONG y = (LONG)(30 * scale);
    OT_EXPECT(hit(hwnd, (LONG)(35 * scale), y) == HTCAPTION);
    OT_EXPECT(hit(hwnd, (LONG)(70 * scale), y) == HTCLIENT);
    OT_EXPECT(hit(hwnd, (LONG)(90 * scale), y) == HTMAXBUTTON);
    if (s->frames == 0) {
        /* A worker cannot read the loop's stack or invalidate a caption. */
        HANDLE thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
        OT_REQUIRE(thread);
        OT_REQUIRE(WaitForSingleObject(thread, 2000) == WAIT_OBJECT_0);
        DWORD code;
        OT_REQUIRE(GetExitCodeThread(thread, &code));
        CloseHandle(thread);
        OT_EXPECT(code == 0);
        OT_EXPECT(hit(hwnd, (LONG)(35 * scale), y) == HTCAPTION);
        POINT max = {(LONG)(90 * scale), y}, drag_pt = {(LONG)(35 * scale), y};
        OT_REQUIRE(ClientToScreen(hwnd, &max) && ClientToScreen(hwnd, &drag_pt));
        s->checking_input = true;
        SendMessageW(hwnd, WM_NCMOUSEMOVE, HTMAXBUTTON, MAKELPARAM(max.x, max.y));
        SendMessageW(hwnd, WM_NCMOUSEMOVE, HTCAPTION, MAKELPARAM(drag_pt.x, drag_pt.y));
        OT_EXPECT(s->leaves == 1);
        check_maximize(hwnd, scale);
        OT_EXPECT(s->presses == 0); /* No second activation through a UI widget. */
        SendMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM((LONG)(35 * scale), y));
        OT_EXPECT(s->presses == 1 && GetCapture() != hwnd);
        MSG pending;
        OT_EXPECT(!PeekMessageW(&pending, hwnd, WM_NCRBUTTONUP, WM_NCRBUTTONUP, PM_REMOVE));
        s->checking_input = false;
        SendMessageW(hwnd, WM_SIZE, SIZE_MINIMIZED, 0);
        OT_EXPECT(portico_window_get_frame_hints().suspended);
        SendMessageW(hwnd, WM_SIZE, SIZE_RESTORED, 0);
        OT_EXPECT(!portico_window_get_frame_hints().suspended);
    }
    portico_window_set_caption_regions(nullptr);
    OT_EXPECT(hit(hwnd, (LONG)(90 * scale), y) == HTCLIENT);
    MONITORINFO monitor = {.cbSize = sizeof monitor};
    OT_REQUIRE(GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor));
    MINMAXINFO info = {};
    SendMessageW(hwnd, WM_GETMINMAXINFO, 0, (LPARAM)&info);
    OT_EXPECT(info.ptMaxPosition.x == monitor.rcWork.left - monitor.rcMonitor.left);
    OT_EXPECT(info.ptMaxPosition.y == monitor.rcWork.top - monitor.rcMonitor.top);
    OT_EXPECT(info.ptMaxSize.x == monitor.rcWork.right - monitor.rcWork.left);
    OT_EXPECT(info.ptMaxSize.y == monitor.rcWork.bottom - monitor.rcWork.top);
}

static bool frame(void *user, const portico_window_surface *surface,
                  const portico_window_input *in) {
    session *s = user;
    HWND hwnd = surface->window;
    RECT client;
    OT_REQUIRE(GetClientRect(hwnd, &client));
    OT_EXPECT(surface->width == (uint32_t)client.right);
    OT_EXPECT(surface->height == (uint32_t)client.bottom);
    if (s->client_frame) {
        OT_EXPECT(portico_window_get_state().decoration == PORTICO_WINDOW_DECORATION_CLIENT);
        check_caption(s, hwnd, surface->scale);
    } else {
        OT_EXPECT(portico_window_get_state().decoration == PORTICO_WINDOW_DECORATION_NATIVE);
    }
    if (s->frames > 0) {
        OT_EXPECT(surface->scale == s->scale);
        OT_EXPECT(in->display_size.x == s->width && in->display_size.y == s->height);
    }
    if (s->frames == 0) {
        change_dpi(s, hwnd, surface->scale == 1.25f ? 144 : 120, true);
        check_limits(hwnd);
    } else if (s->frames == 1) {
        change_dpi(s, hwnd, 168, false);
        OT_EXPECT(s->resizes == 1);
    } else {
        portico_window_close();
    }
    ++s->frames;
    return true;
}

int main(void) {
    OT_REQUIRE_CONFORMS();
    for (int client = 0; client < 2; ++client) {
        session s = {.client_frame = client != 0};
        const portico_window_opts opts = {.width = 320,
                                          .height = 220,
                                          .client_side_decorations = s.client_frame,
                                          .user = &s,
                                          .on_event = observe,
                                          .frame = frame};
        OT_EXPECT(portico_window_run(&opts) == 0);
        OT_EXPECT(s.frames == 3);
        OT_EXPECT(!portico_window_get_geometry(nullptr, nullptr));
    }
    return OT_REPORT();
}
