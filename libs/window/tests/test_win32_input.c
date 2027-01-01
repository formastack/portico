/* Only send messages to the HWND borrowed from this window's frame.
 * No global keyboard state, pointer warping or installed IME is needed. */
#define WIN32_LEAN_AND_MEAN
#include "optics_test.h"
#include "win32/ime_text.h"
#include <portico/window.h>

typedef struct session {
    uint64_t sequence;
    unsigned frames, commits, clears, buttons, enters, moves;
    bool sending, consume_right, consume_cancel, cancel_on_press;
    portico_window_event_button button;
} session;

static void check_preedit_offsets(void) {
    const WCHAR text[] = {'a', 0xd83d, 0xde00, 0x4e2d};
    OT_EXPECT(w32_preedit_offset(text, 4, 0, 8) == 0);
    OT_EXPECT(w32_preedit_offset(text, 4, 1, 8) == 1);
    OT_EXPECT(w32_preedit_offset(text, 4, 2, 8) == 1);
    OT_EXPECT(w32_preedit_offset(text, 4, 3, 8) == 5);
    OT_EXPECT(w32_preedit_offset(text, 4, 4, 8) == 8);
    OT_EXPECT(w32_preedit_offset(text, 4, -1, 8) == 8);
    OT_EXPECT(w32_preedit_offset(text, 4, 3, 1) == 1);
}

static portico_window_event_disposition on_event(portico_window_event *ev, void *user) {
    session *s = user;
    OT_EXPECT(ev->sequence > s->sequence);
    s->sequence = ev->sequence;
    if (!s->sending)
        return PORTICO_WINDOW_EVENT_PASS;
    switch (ev->type) {
    case PORTICO_WINDOW_EVENT_TEXT_COMMIT:
        OT_REQUIRE(ev->text.utf8 && ev->text.len > 0);
        OT_EXPECT(ev->text.utf8[ev->text.len] == '\0');
        ++s->commits;
        break;
    case PORTICO_WINDOW_EVENT_PREEDIT:
        OT_EXPECT(ev->preedit.len == 0);
        ++s->clears;
        break;
    case PORTICO_WINDOW_EVENT_POINTER_ENTER:
        ++s->enters;
        break;
    case PORTICO_WINDOW_EVENT_POINTER_MOVE:
        ++s->moves;
        break;
    case PORTICO_WINDOW_EVENT_POINTER_BUTTON:
        ++s->buttons;
        s->button = ev->button;
        if (s->cancel_on_press && ev->button.pressed)
            OT_REQUIRE(ReleaseCapture());
        if ((s->consume_right && ev->button.button == PORTICO_WINDOW_BUTTON_RIGHT) ||
            (s->consume_cancel && !ev->button.pressed))
            return PORTICO_WINDOW_EVENT_DROP;
        break;
    default:
        break;
    }
    return PORTICO_WINDOW_EVENT_PASS;
}

static void check_mouse(session *s, HWND wnd, float scale) {
    SendMessageW(wnd, WM_MOUSELEAVE, 0, 0);
    SendMessageW(wnd, WM_MOUSEMOVE, 0, MAKELPARAM(4, 8));
    SendMessageW(wnd, WM_MOUSEMOVE, 0, MAKELPARAM(5, 9));
    OT_EXPECT(s->enters == 1 && s->moves == 1);
    SendMessageW(wnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(16, 24));
    OT_EXPECT(GetCapture() == wnd);
    OT_EXPECT(s->button.pressed && s->button.button == PORTICO_WINDOW_BUTTON_LEFT);
    OT_EXPECT_NEAR(s->button.x, 16.0f / scale, 0.001);
    OT_EXPECT_NEAR(s->button.y, 24.0f / scale, 0.001);

    /* A consumed second press still participates in physical capture. */
    s->consume_right = true;
    SendMessageW(wnd, WM_RBUTTONDOWN, MK_LBUTTON | MK_RBUTTON, MAKELPARAM(11, 17));
    SendMessageW(wnd, WM_MOUSELEAVE, 0, 0);
    SendMessageW(wnd, WM_MOUSEMOVE, MK_LBUTTON | MK_RBUTTON, MAKELPARAM(-3, 8));
    OT_EXPECT(s->enters == 1 && s->moves == 2);
    SendMessageW(wnd, WM_LBUTTONUP, MK_RBUTTON, MAKELPARAM(-4, 27));
    OT_EXPECT(GetCapture() == wnd);
    OT_EXPECT(!s->button.pressed && s->button.button == PORTICO_WINDOW_BUTTON_LEFT);
    OT_EXPECT_NEAR(s->button.x, -4.0f / scale, 0.001);
    OT_EXPECT_NEAR(s->button.y, 27.0f / scale, 0.001);
    SendMessageW(wnd, WM_RBUTTONUP, 0, MAKELPARAM(-4, 27));
    OT_EXPECT(GetCapture() != wnd && s->buttons == 4);
    s->consume_right = false;
    SendMessageW(wnd, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
    SendMessageW(wnd, WM_MOUSEHWHEEL, MAKEWPARAM(0, WHEEL_DELTA / 2), 0);
}

static void check_text(session *s, HWND wnd) {
    OT_EXPECT(SendMessageW(wnd, WM_UNICHAR, UNICODE_NOCHAR, 0) == TRUE);
    SendMessageW(wnd, WM_UNICHAR, 0x110000, 1);
    SendMessageW(wnd, WM_CHAR, 0x7f, 1);
    SendMessageW(wnd, WM_CHAR, 0xd83d, 1);
    SendMessageW(wnd, WM_CHAR, 0xde00, 1);
    SendMessageW(wnd, WM_UNICHAR, 0x4e2d, 1);
    OT_EXPECT(s->commits == 2);

    /* An IME transition and a focus transition each break a partial pair. */
    SendMessageW(wnd, WM_CHAR, 0xd83d, 1);
    SendMessageW(wnd, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(wnd, WM_CHAR, 'x', 1);
    SendMessageW(wnd, WM_UNICHAR, 'x', 1);
    SendMessageW(wnd, WM_IME_COMPOSITION, 0, 0);
    SendMessageW(wnd, WM_CHAR, 0xde00, 1);
    SendMessageW(wnd, WM_CHAR, 'a', 1);
    OT_EXPECT(s->commits == 3 && s->clears == 1);
    SendMessageW(wnd, WM_KEYDOWN, VK_F2, 1);
    SendMessageW(wnd, WM_KEYDOWN, VK_F2, (1u << 30) | 1u);
    SendMessageW(wnd, WM_CHAR, 0xd83d, 1);
    SendMessageW(wnd, WM_KILLFOCUS, 0, 0);
    SendMessageW(wnd, WM_SETFOCUS, 0, 0);
    SendMessageW(wnd, WM_CHAR, 0xde00, 1);
    SendMessageW(wnd, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(wnd, WM_KILLFOCUS, 0, 0);
    SendMessageW(wnd, WM_SETFOCUS, 0, 0);
    SendMessageW(wnd, WM_CHAR, 'b', 1);
    OT_EXPECT(s->commits == 4 && s->clears == 2);
}

static void check_cancel(session *s, HWND wnd) {
    s->consume_cancel = true;
    SendMessageW(wnd, WM_MBUTTONDOWN, MK_MBUTTON, MAKELPARAM(8, 8));
    SendMessageW(wnd, WM_CANCELMODE, 0, 0);
    OT_EXPECT(!s->button.pressed && s->button.x < 0 && s->button.y < 0);
    OT_EXPECT(GetCapture() != wnd);
    SendMessageW(wnd, WM_MBUTTONUP, 0, MAKELPARAM(8, 8));
    OT_EXPECT(s->buttons == 6);
    s->consume_cancel = false;
    s->cancel_on_press = true;
    SendMessageW(wnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(8, 8));
    OT_EXPECT(!s->button.pressed && s->buttons == 8);
    s->cancel_on_press = false;

    /* Both side buttons share capture. Cancellation must release each
     * exactly once, even when the physical ups arrive afterwards. */
    const LPARAM point = MAKELPARAM(8, 8);
    OT_EXPECT(SendMessageW(wnd, WM_XBUTTONDOWN, MAKEWPARAM(MK_XBUTTON1, XBUTTON1), point) == TRUE);
    OT_EXPECT(s->button.pressed && s->button.button == PORTICO_WINDOW_BUTTON_BACK);
    OT_EXPECT(SendMessageW(wnd, WM_XBUTTONDOWN, MAKEWPARAM(MK_XBUTTON1 | MK_XBUTTON2, XBUTTON2),
                           point) == TRUE);
    OT_EXPECT(s->button.pressed && s->button.button == PORTICO_WINDOW_BUTTON_FORWARD);
    OT_EXPECT(GetCapture() == wnd && s->buttons == 10);
    SendMessageW(wnd, WM_CANCELMODE, 0, 0);
    OT_EXPECT(GetCapture() != wnd && !s->button.pressed && s->buttons == 12);
    OT_EXPECT(SendMessageW(wnd, WM_XBUTTONUP, MAKEWPARAM(MK_XBUTTON2, XBUTTON1), point) == TRUE);
    OT_EXPECT(SendMessageW(wnd, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), point) == TRUE);
    OT_EXPECT(s->buttons == 12);

    SendMessageW(wnd, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(8, 8));
    SendMessageW(wnd, WM_KILLFOCUS, 0, 0);
    OT_EXPECT(GetCapture() != wnd && !s->button.pressed && s->buttons == 14);
}

static bool frame(void *user, const portico_window_surface *surface,
                  const portico_window_input *in) {
    session *s = user;
    OT_REQUIRE(surface->kind == PORTICO_WINDOW_SURFACE_WIN32 && surface->window);
    s->sending = true;
    if (s->frames == 0) {
        check_mouse(s, surface->window, surface->scale);
        check_text(s, surface->window);
    } else if (s->frames == 1) {
        OT_EXPECT_STR_EQ(in->text_utf8, "\xf0\x9f\x98\x80\xe4\xb8\xad"
                                        "ab");
        OT_EXPECT(in->key_count == 2 && in->keys[0].key == PORTICO_WINDOW_KEY_F2 &&
                  !in->keys[0].repeat && in->keys[1].repeat);
        OT_EXPECT(!portico_window_input_key_down(in, PORTICO_WINDOW_KEY_F2));
        OT_EXPECT(in->mouse_pressed[PORTICO_WINDOW_BUTTON_LEFT]);
        OT_EXPECT(in->mouse_released[PORTICO_WINDOW_BUTTON_LEFT]);
        OT_EXPECT(!in->mouse_pressed[PORTICO_WINDOW_BUTTON_RIGHT]);
        OT_EXPECT(!in->mouse_released[PORTICO_WINDOW_BUTTON_RIGHT]);
        OT_EXPECT(!in->mouse_released[PORTICO_WINDOW_BUTTON_BACK]);
        OT_EXPECT(!in->mouse_released[PORTICO_WINDOW_BUTTON_FORWARD]);
        OT_EXPECT(in->scroll_y == 1 && in->scroll_pixels_y == 0);
        OT_EXPECT(in->scroll_pixels_x == -20 && in->scroll_x == 0);
        check_cancel(s, surface->window);
    } else {
        for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; ++i) {
            OT_EXPECT(!in->mouse_down[i] && !in->mouse_pressed[i]);
            OT_EXPECT(in->mouse_released[i]);
        }
        OT_EXPECT(!in->text_utf8[0] && !in->preedit_utf8[0] && !in->key_count);
        portico_window_close();
    }
    s->sending = false;
    ++s->frames;
    return true;
}

int main(void) {
    OT_REQUIRE_CONFORMS();
    check_preedit_offsets();
    session s = {};
    const portico_window_opts opts = {
        .width = 160, .height = 120, .user = &s, .on_event = on_event, .frame = frame};
    OT_EXPECT(portico_window_run(&opts) == 0);
    OT_EXPECT(s.frames == 3);
    return OT_REPORT();
}
