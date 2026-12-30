/* Exercise synchronous DPI notifications without moving the user's pointer
 * or changing the system DPI. The HWND and its client rect are real. */
#define WIN32_LEAN_AND_MEAN
#include "optics_test.h"
#include <portico/window.h>
#include <windows.h>

typedef struct session {
    unsigned frames, scales, resizes;
    float scale;
    int32_t width, height;
} session;

static portico_window_event_disposition observe(portico_window_event *ev, void *user) {
    session *s = user;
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

static bool frame(void *user, const portico_window_surface *surface,
                  const portico_window_input *in) {
    session *s = user;
    HWND hwnd = surface->window;
    RECT client;
    OT_REQUIRE(GetClientRect(hwnd, &client));
    OT_EXPECT(surface->width == (uint32_t)client.right);
    OT_EXPECT(surface->height == (uint32_t)client.bottom);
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
    session s = {};
    const portico_window_opts opts = {
        .width = 320, .height = 220, .user = &s, .on_event = observe, .frame = frame};
    OT_EXPECT(portico_window_run(&opts) == 0);
    OT_EXPECT(s.frames == 3);
    OT_EXPECT(!portico_window_get_geometry(nullptr, nullptr));
    return OT_REPORT();
}
