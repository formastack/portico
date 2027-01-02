/* Win32 message dispatch, native input translation and IMM32 composition. */
#include "win32/internal.h"

#include "win32/ime_text.h"
#include <limits.h>

/* ------------------------------------------------------------------ */
/*  Input mapping (platform_input.h contract)                         */
/* ------------------------------------------------------------------ */

/* Win32 button message → ui mouse index, via the shared portico_window_pointer_button
 * layer (platform_input.h) so the Win32-only codes stay inside this file.
 * X1/X2 map to back/forward. Unknown buttons return -1 and are ignored. */
static int mouse_index(UINT msg, WPARAM wp) {
    portico_window_pointer_button b;
    switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
        b = PORTICO_WINDOW_POINTER_BUTTON_LEFT;
        break;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        b = PORTICO_WINDOW_POINTER_BUTTON_RIGHT;
        break;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
        b = PORTICO_WINDOW_POINTER_BUTTON_MIDDLE;
        break;
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
        b = GET_XBUTTON_WPARAM(wp) == XBUTTON1   ? PORTICO_WINDOW_POINTER_BUTTON_BACK
            : GET_XBUTTON_WPARAM(wp) == XBUTTON2 ? PORTICO_WINDOW_POINTER_BUTTON_FORWARD
                                                 : PORTICO_WINDOW_POINTER_BUTTON_UNKNOWN;
        break;
    default:
        b = PORTICO_WINDOW_POINTER_BUTTON_UNKNOWN;
        break;
    }
    return portico_window_pointer_button_index(b);
}

static void w32_release_pointer_lock(w32_platform *pl) {
    if (!pl || !pl->pointer_locked)
        return;
    pl->pointer_locked = false;
    RAWINPUTDEVICE rid = {.usUsagePage = 0x01, .usUsage = 0x02, .dwFlags = RIDEV_REMOVE};
    RegisterRawInputDevices(&rid, 1, sizeof rid);
    ClipCursor(nullptr);
    w32_apply_cursor(portico_window_cursor_current());
}

PORTICO_WINDOW_API bool portico_window_set_pointer_lock(bool locked) {
    w32_platform *pl = w32_active_platform();
    if (!locked) {
        w32_release_pointer_lock(pl);
        return true;
    }
    if (!pl || !pl->hwnd || GetFocus() != pl->hwnd)
        return false;
    if (pl->pointer_locked)
        return true;
    RECT rect;
    if (!GetClientRect(pl->hwnd, &rect))
        return false;
    POINT tl = {rect.left, rect.top}, br = {rect.right, rect.bottom};
    ClientToScreen(pl->hwnd, &tl);
    ClientToScreen(pl->hwnd, &br);
    RECT clip = {tl.x, tl.y, br.x, br.y};
    RAWINPUTDEVICE rid = {
        .usUsagePage = 0x01, .usUsage = 0x02, .dwFlags = 0, .hwndTarget = pl->hwnd};
    if (!RegisterRawInputDevices(&rid, 1, sizeof rid) || !ClipCursor(&clip))
        return false;
    pl->pointer_locked = true;
    SetCursor(nullptr);
    return true;
}

PORTICO_WINDOW_API bool portico_window_pointer_locked(void) {
    w32_platform *pl = w32_active_platform();
    return pl && pl->pointer_locked;
}

/* Virtual-key code → key id: the shared keymap decides (ADR-0202); this
 * backend supplies the key's unmodified character in the active layout.
 * Pure modifiers and VK_PROCESSKEY (IME-owned) have none, so they map to 0
 * and are not recorded (modifiers live in portico_window_input.mods). */
static int vk_to_key(WPARAM vk) {
    return portico_window_key_from_win32((uint32_t)vk, MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_CHAR));
}

/* The shared keymap's virtual-key constants are <winuser.h>'s. */
static_assert(PORTICO_WINDOW_VK_BACK == VK_BACK, "VK_BACK");
static_assert(PORTICO_WINDOW_VK_TAB == VK_TAB, "VK_TAB");
static_assert(PORTICO_WINDOW_VK_RETURN == VK_RETURN, "VK_RETURN");
static_assert(PORTICO_WINDOW_VK_ESCAPE == VK_ESCAPE, "VK_ESCAPE");
static_assert(PORTICO_WINDOW_VK_END == VK_END, "VK_END");
static_assert(PORTICO_WINDOW_VK_HOME == VK_HOME, "VK_HOME");
static_assert(PORTICO_WINDOW_VK_LEFT == VK_LEFT, "VK_LEFT");
static_assert(PORTICO_WINDOW_VK_UP == VK_UP, "VK_UP");
static_assert(PORTICO_WINDOW_VK_RIGHT == VK_RIGHT, "VK_RIGHT");
static_assert(PORTICO_WINDOW_VK_DOWN == VK_DOWN, "VK_DOWN");
static_assert(PORTICO_WINDOW_VK_DELETE == VK_DELETE, "VK_DELETE");
static_assert(PORTICO_WINDOW_VK_NUMPAD0 == VK_NUMPAD0, "VK_NUMPAD0");
static_assert(PORTICO_WINDOW_VK_NUMPAD9 == VK_NUMPAD9, "VK_NUMPAD9");
static_assert(PORTICO_WINDOW_VK_MULTIPLY == VK_MULTIPLY, "VK_MULTIPLY");
static_assert(PORTICO_WINDOW_VK_ADD == VK_ADD, "VK_ADD");
static_assert(PORTICO_WINDOW_VK_SEPARATOR == VK_SEPARATOR, "VK_SEPARATOR");
static_assert(PORTICO_WINDOW_VK_SUBTRACT == VK_SUBTRACT, "VK_SUBTRACT");
static_assert(PORTICO_WINDOW_VK_DECIMAL == VK_DECIMAL, "VK_DECIMAL");
static_assert(PORTICO_WINDOW_VK_DIVIDE == VK_DIVIDE, "VK_DIVIDE");
static_assert(PORTICO_WINDOW_VK_F1 == VK_F1, "VK_F1");
static_assert(PORTICO_WINDOW_VK_F12 == VK_F12, "VK_F12");
static_assert(PORTICO_WINDOW_WIN32_DEAD_CHAR_BIT == 0x80000000u, "MAPVK_VK_TO_CHAR dead-key bit");

/* Modifier level state, sampled from the thread's key state. Called from the
 * input message handlers, where GetKeyState reflects the state at the time
 * the message was generated. */
static void update_mods(w32_platform *pl) {
    uint32_t m = 0;
    if (GetKeyState(VK_SHIFT) & 0x8000)
        m |= PORTICO_WINDOW_MOD_SHIFT;
    if (GetKeyState(VK_CONTROL) & 0x8000)
        m |= PORTICO_WINDOW_MOD_CTRL;
    if (GetKeyState(VK_MENU) & 0x8000)
        m |= PORTICO_WINDOW_MOD_ALT;
    if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000))
        m |= PORTICO_WINDOW_MOD_SUPER;
    portico_window_emit_modifiers(&pl->acc, m);
}

static void on_key(w32_platform *pl, WPARAM vk, LPARAM lp, bool down_edge) {
    update_mods(pl);
    int key = vk_to_key(vk);
    uint32_t hw = (uint32_t)((lp >> 16) & 0xffu);
    bool extended = (lp & (1u << 24)) != 0;
    portico_window_scancode sc = portico_window_scancode_from_win32(hw, extended);
    if (!key && sc == PORTICO_WINDOW_SCANCODE_NONE)
        return;
    /* lParam bit 30: previous key state — 1 on auto-repeat WM_KEYDOWN. */
    bool repeat = down_edge && (lp & (1u << 30)) != 0;
    portico_window_emit_key_physical(&pl->acc, key, sc, down_edge, repeat);
}

/* WM_CHAR carries a UTF-16 code unit; surrogate pairs arrive as two
 * consecutive messages. Suppressed entirely while an IME composition is
 * active: committed text then arrives via GCS_RESULTSTR instead, and taking
 * both would double-insert. */
static void on_char(w32_platform *pl, WPARAM wParam) {
    if (pl->ime_composing)
        return;
    uint32_t wc = (uint32_t)(WCHAR)wParam;
    if (pl->pending_high_surrogate) {
        uint32_t hi = pl->pending_high_surrogate;
        pl->pending_high_surrogate = 0;
        if (wc >= 0xDC00 && wc <= 0xDFFF) {
            portico_window_emit_text_cp(&pl->acc,
                                        0x10000u + ((hi - 0xD800u) << 10) + (wc - 0xDC00u));
            return;
        }
        /* Lone lead surrogate: drop it, fall through with this code unit. */
    }
    if (wc >= 0xD800 && wc <= 0xDBFF) {
        pl->pending_high_surrogate = wc;
        return;
    }
    if (wc >= 0xDC00 && wc <= 0xDFFF)
        return; /* lone trail surrogate */
    portico_window_emit_text_cp(&pl->acc, wc);
}

/* The host can consume or remap cancellation edges. As on touch cancel,
 * release any remaining held state outside the window. */
static void clear_cancelled_buttons(w32_platform *pl) {
    pl->acc.cx = pl->acc.cy = -100000.0;
    for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; ++i) {
        pl->acc.released[i] |= pl->acc.down[i];
        pl->acc.down[i] = false;
        pl->acc.pressed[i] = false;
    }
}

/* Capture follows the physical chord. A host may consume an edge or remap
 * its button before it reaches the frame snapshot. */
static void on_mouse_button(w32_platform *pl, UINT msg, WPARAM wp, LPARAM lp, bool down_edge) {
    int i = mouse_index(msg, wp);
    if (i < 0)
        return;
    unsigned bit = 1u << i;
    if (down_edge) {
        pl->captured_buttons |= bit;
        if (GetCapture() != pl->hwnd)
            SetCapture(pl->hwnd);
    } else {
        if (!(pl->captured_buttons & bit))
            return;
        pl->captured_buttons &= ~bit;
    }
    update_mods(pl);
    w32_caption_press press = {.message = msg};
    w32_caption_press *previous = pl->caption_press;
    pl->caption_press = down_edge ? &press : nullptr;
    portico_window_emit_button(&pl->acc,
                               (portico_window_event_button){.x = GET_X_LPARAM(lp) / pl->scale,
                                                             .y = GET_Y_LPARAM(lp) / pl->scale,
                                                             .button = i,
                                                             .pressed = down_edge});
    pl->caption_press = previous;
    /* A queued WM_NCLBUTTONDOWN could arrive after a cancelled press and
     * enter a modal drag with no matching release. Consume this request
     * now, only if the original press still owns capture. */
    if (press.hit && pl->running && !pl->fullscreen && (pl->captured_buttons & bit) &&
        GetCapture() == pl->hwnd) {
        ReleaseCapture();
        DefWindowProcW(pl->hwnd, msg == WM_RBUTTONDOWN ? WM_NCRBUTTONUP : WM_NCLBUTTONDOWN,
                       (WPARAM)press.hit, press.screen_point);
        return;
    }
    /* An on_event callback can synchronously lose capture before this
     * press has been folded. */
    if (down_edge && !pl->captured_buttons)
        clear_cancelled_buttons(pl);
    if (!pl->captured_buttons && !pl->maximize_command && GetCapture() == pl->hwnd)
        ReleaseCapture();
}

/* A cancelled drag may never receive its physical up. Release outside the
 * window so the interruption cannot activate a widget under the cursor. */
static void cancel_buttons(w32_platform *pl) {
    unsigned held = pl->captured_buttons;
    if (!held && !pl->maximize_command)
        return;
    pl->maximize_command = 0;
    pl->captured_buttons = 0;
    if (GetCapture() == pl->hwnd)
        ReleaseCapture();
    for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; ++i) {
        if (held & (1u << i))
            portico_window_emit_button(
                &pl->acc,
                (portico_window_event_button){.x = -100000.0f, .y = -100000.0f, .button = i});
    }
    clear_cancelled_buttons(pl);
}

/* Wheel: WM_MOUSEWHEEL positive = wheel up (away from the user), which is
 * ui's positive scroll_y direction, so vertical deltas pass straight
 * through; WM_MOUSEHWHEEL positive = tilt right, which the Wayland backend
 * reports as negative scroll_x, so horizontal is inverted. Deltas that are
 * an exact multiple of WHEEL_DELTA go to the step channel (scroll_x/y);
 * smaller high-resolution deltas go to the pixel channel (scroll_pixels_*).
 * ui consumes both channels additively (slider.c, textarea.c), so a delta
 * must land in exactly one — splitting by magnitude avoids double-counting
 * while keeping smooth wheels smooth. */
static void on_mouse_wheel(w32_platform *pl, WPARAM wParam, bool horizontal) {
    int delta = GET_WHEEL_DELTA_WPARAM(wParam);
    update_mods(pl);
    double notch = (double)delta / (double)WHEEL_DELTA;
    if (horizontal)
        notch = -notch;
    bool continuous = (delta % WHEEL_DELTA != 0);
    double ui = continuous ? notch * PORTICO_WINDOW_SCROLL_PIXELS_PER_NOTCH : notch;
    portico_window_emit_scroll(&pl->acc, horizontal ? ui : 0, horizontal ? 0 : ui, continuous);
}

/* ------------------------------------------------------------------ */
/*  IME (IMM32)                                                        */
/* ------------------------------------------------------------------ */

/* Point the IME's composition/candidate windows at the ui caret. The caret
 * rect is in logical UI space; IMM32 wants physical client coordinates. */
void w32_ime_update_position(w32_platform *pl) {
    if (!pl->ui)
        return;
    portico_window_rect caret = pl->ui_frame.text.caret;
    if (caret.w <= 0.0f)
        return;
    HIMC himc = ImmGetContext(pl->hwnd);
    if (!himc)
        return;
    LONG cx = (LONG)lroundf(caret.x * pl->scale);
    LONG cy = (LONG)lroundf(caret.y * pl->scale);
    COMPOSITIONFORM cf = {CFS_POINT, {cx, cy}, {0, 0, 0, 0}};
    ImmSetCompositionWindow(himc, &cf);
    CANDIDATEFORM cand = {0, CFS_CANDIDATEPOS, {cx, cy}, {0, 0, 0, 0}};
    ImmSetCandidateWindow(himc, &cand);
    ImmReleaseContext(pl->hwnd, himc);
}

/* The intercept callback receives the complete, terminated commit even
 * when the fixed-size frame snapshot can only keep its UTF-8 prefix. */
static void ime_commit(w32_platform *pl, HIMC himc) {
    LONG size = ImmGetCompositionStringW(himc, GCS_RESULTSTR, nullptr, 0);
    if (size <= 0 || size % sizeof(WCHAR))
        return;
    int units = (int)(size / sizeof(WCHAR));
    if (units > INT_MAX / 3)
        return;
    WCHAR local[PORTICO_WINDOW_TEXT_MAX];
    char bytes[3 * PORTICO_WINDOW_TEXT_MAX + 1];
    WCHAR *text = local;
    char *utf8 = bytes;
    if ((size_t)size > sizeof local) {
        text = malloc((size_t)size + (size_t)units * 3 + 1);
        if (!text)
            return;
        utf8 = (char *)(text + units);
    }
    if (ImmGetCompositionStringW(himc, GCS_RESULTSTR, text, (DWORD)size) == size) {
        int n = WideCharToMultiByte(CP_UTF8, 0, text, units, utf8, 3 * units, nullptr, nullptr);
        if (n > 0) {
            utf8[n] = '\0';
            portico_window_emit_text(&pl->acc, utf8, (size_t)n);
        }
    }
    if (text != local)
        free(text);
}

/* WM_IME_COMPOSITION: pull the composition/result strings out of the input
 * context into the accumulator. Composition strings are read as UTF-16 and
 * transcoded; cursor/clause offsets are WCHAR indices, converted to UTF-8
 * byte offsets (ui's preedit contract) by re-encoding the prefix. */
static void ime_read_composition(w32_platform *pl, LPARAM flags) {
    HIMC himc = ImmGetContext(pl->hwnd);
    if (!himc)
        return;

    if (flags & GCS_RESULTSTR) {
        ime_commit(pl, himc);
        /* Result committed: the composition is over, preedit clears. */
        portico_window_emit_preedit(&pl->acc, (portico_window_event_preedit){.utf8 = ""});
    }

    if (flags & (GCS_COMPSTR | GCS_CURSORPOS | GCS_COMPATTR)) {
        WCHAR wbuf[PORTICO_WINDOW_PREEDIT_MAX];
        LONG bytes = ImmGetCompositionStringW(himc, GCS_COMPSTR, wbuf, sizeof wbuf);
        LONG wlen = bytes > 0 && (size_t)bytes <= sizeof wbuf ? (LONG)(bytes / sizeof(WCHAR)) : 0;
        char u8[3 * PORTICO_WINDOW_PREEDIT_MAX];
        int n = wlen > 0 ? WideCharToMultiByte(CP_UTF8, 0, wbuf, (int)wlen, u8, (int)sizeof u8,
                                               nullptr, nullptr)
                         : 0;
        char pre[PORTICO_WINDOW_PREEDIT_MAX];
        size_t kept = portico_window_utf8_floor_boundary(u8, (size_t)n, sizeof pre - 1);
        memcpy(pre, u8, kept);
        pre[kept] = '\0';

        LONG cur = ImmGetCompositionStringW(himc, GCS_CURSORPOS, nullptr, 0);
        uint32_t pcursor = w32_preedit_offset(wbuf, wlen, cur, kept);

        /* Active clause: the run of ATTR_TARGET_* bytes under conversion.
         * IMM32 reports one attribute byte per WCHAR. */
        uint32_t p_lo = 0, p_hi = 0;
        if (wlen > 0) {
            BYTE attr[PORTICO_WINDOW_PREEDIT_MAX];
            LONG abytes = ImmGetCompositionStringW(himc, GCS_COMPATTR, attr, sizeof attr);
            if (abytes > wlen)
                abytes = wlen;
            LONG lo = -1, hi = -1;
            for (LONG i = 0; i < abytes; i++) {
                bool target =
                    attr[i] == ATTR_TARGET_CONVERTED || attr[i] == ATTR_TARGET_NOTCONVERTED;
                if (target && lo < 0)
                    lo = i;
                else if (!target && lo >= 0) {
                    hi = i;
                    break;
                }
            }
            if (lo >= 0) {
                if (hi < 0)
                    hi = abytes;
                p_lo = w32_preedit_offset(wbuf, wlen, lo, kept);
                p_hi = w32_preedit_offset(wbuf, wlen, hi, kept);
            }
        }
        portico_window_emit_preedit(
            &pl->acc, (portico_window_event_preedit){
                          .utf8 = pre, .cursor = pcursor, .sel_lo = p_lo, .sel_hi = p_hi});
    }

    ImmReleaseContext(pl->hwnd, himc);
}

/* Native composition can end without WM_IME_ENDCOMPOSITION, for example
 * when keyboard focus moves to another window. Never pair surrogate halves
 * from different text sessions. */
static void ime_end(w32_platform *pl) {
    pl->pending_high_surrogate = 0;
    bool active = pl->ime_composing || pl->acc.preedit[0];
    pl->ime_composing = false;
    if (active)
        portico_window_emit_preedit(&pl->acc, (portico_window_event_preedit){.utf8 = ""});
}

/* ------------------------------------------------------------------ */
/*  Window procedure                                                   */
/* ------------------------------------------------------------------ */

/* WM_SIZE packs only the low 16 bits of each dimension. Read both
 * dimensions together and keep pixel-only changes visible to the presenter.
 * A restored or unhidden surface needs a paint even at the previous size. */
void w32_sync_client(w32_platform *pl, HWND hwnd) {
    RECT r;
    if (!GetClientRect(hwnd, &r) || r.right <= 0 || r.bottom <= 0 || IsIconic(hwnd)) {
        pl->minimized = true;
        return;
    }
    uint32_t pw = (uint32_t)r.right, ph = (uint32_t)r.bottom;
    if (pl->minimized || pl->pixel_width != pw || pl->pixel_height != ph)
        pl->resized = true;
    pl->minimized = false;
    pl->pixel_width = pw;
    pl->pixel_height = ph;
    const int w = (int)lround(fmax(1.0, pw / (double)pl->scale));
    const int h = (int)lround(fmax(1.0, ph / (double)pl->scale));
    if (pl->width != w || pl->height != h) {
        /* Old logical hit rectangles cannot outlive a layout change. */
        pl->frame.drag_count = 0;
        pl->frame.maximize = (portico_window_rect){};
        pl->width = w;
        pl->height = h;
        portico_window_emit_resize((uint32_t)w, (uint32_t)h);
    }
}

static LRESULT frame_hit(w32_platform *pl, HWND hwnd, LPARAM pos) {
    POINT pt = {GET_X_LPARAM(pos), GET_Y_LPARAM(pos)};
    RECT bounds;
    if (!ScreenToClient(hwnd, &pt) || !GetClientRect(hwnd, &bounds))
        return HTCLIENT;
    w32_frame *frame = &pl->frame;
    frame->width = bounds.right;
    frame->height = bounds.bottom;
    if (frame->resize_border > 0.0f) {
        const int border = (int)lroundf(frame->resize_border * pl->scale);
        frame->border_x = border > 0 ? border : 1;
        frame->border_y = frame->border_x;
    } else {
        const UINT dpi = (UINT)lroundf(pl->scale * 96.0f);
        const int extra = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
        frame->border_x = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + extra;
        frame->border_y = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + extra;
    }
    frame->scale = pl->scale;
    frame->maximized = IsZoomed(hwnd) != 0;
    frame->fullscreen = pl->fullscreen;
    portico_window_resize_edge edge = {};
    switch (w32_frame_hit_test(frame, pt.x, pt.y, &edge)) {
    case W32_FRAME_MAXIMIZE:
        return HTMAXBUTTON;
    case W32_FRAME_DRAG:
        return HTCAPTION;
    case W32_FRAME_RESIZE:
        return w32_resize_hit(edge);
    case W32_FRAME_CLIENT:
        return HTCLIENT;
    }
    return HTCLIENT;
}

/* Unlike the client input accumulator, native caption clicks must survive
 * a non-client leave and a press/release pair between two UI frames. The
 * client paints this button and receives its hover, never a second click. */
static void finish_maximize(w32_platform *pl, HWND hwnd, LPARAM screen) {
    const UINT command = pl->maximize_command;
    pl->maximize_command = 0;
    if (GetCapture() != hwnd)
        return;
    const bool inside = frame_hit(pl, hwnd, screen) == HTMAXBUTTON;
    if (!pl->captured_buttons)
        ReleaseCapture();
    if (inside && pl->running && !pl->fullscreen && !pl->minimized &&
        command == (IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE)) {
        SendMessageW(hwnd, WM_SYSCOMMAND, command, screen);
        pl->force_paint = true;
    }
}

LRESULT CALLBACK w32_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    w32_platform *pl = (w32_platform *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
    case WM_NCCREATE:
        /* Publish pl for every later message; lpCreateParams carries it. */
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lParam)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wParam, lParam);

    case WM_NCCALCSIZE:
        /* With WS_OVERLAPPEDWINDOW intact, DWM still owns shadow, corners,
         * the system menu and snap eligibility. Only the inset changes. */
        if (pl && pl->client_frame) {
            /* A maximized HWND may extend beyond rcWork by its invisible
             * resize border even after WM_GETMINMAXINFO. Constrain the
             * proposed client, using the destination monitor on moves. */
            if (!pl->fullscreen && IsZoomed(hwnd) && lParam) {
                RECT *client = wParam ? &((NCCALCSIZE_PARAMS *)lParam)->rgrc[0] : (RECT *)lParam;
                MONITORINFO mi = {.cbSize = sizeof mi};
                RECT clipped;
                if (GetMonitorInfoW(MonitorFromRect(client, MONITOR_DEFAULTTONEAREST), &mi) &&
                    IntersectRect(&clipped, client, &mi.rcWork))
                    *client = clipped;
            }
            return 0;
        }
        break;
    case WM_NCACTIVATE:
        if (pl && pl->client_frame) {
            pl->force_paint = true;
            return DefWindowProcW(hwnd, msg, wParam, -1);
        }
        break;
    case WM_NCHITTEST:
        if (pl && pl->client_frame)
            return frame_hit(pl, hwnd, lParam);
        break;
    case WM_NCMOUSEMOVE:
        if (pl && pl->client_frame && wParam == HTMAXBUTTON) {
            /* Windows needs the native hover for Snap Layouts. Mirror it
             * into client space for the app's own rollover and tooltip. */
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (ScreenToClient(hwnd, &pt)) {
                const bool enter = !pl->maximize_hover && !pl->cursor_inside;
                pl->maximize_hover = true;
                portico_window_emit_pointer(&pl->acc,
                                            enter ? PORTICO_WINDOW_EVENT_POINTER_ENTER
                                                  : PORTICO_WINDOW_EVENT_POINTER_MOVE,
                                            pt.x / (double)pl->scale, pt.y / (double)pl->scale);
                TRACKMOUSEEVENT tme = {sizeof tme, TME_LEAVE | TME_NONCLIENT, hwnd, 0};
                TrackMouseEvent(&tme);
            }
            break;
        }
        /* Moving directly to a draggable strip stays non-client, so no
         * WM_NCMOUSELEAVE is guaranteed for the button itself. */
        [[fallthrough]];
    case WM_NCMOUSELEAVE:
        if (pl && pl->maximize_hover) {
            pl->maximize_hover = false;
            portico_window_emit_pointer(&pl->acc, PORTICO_WINDOW_EVENT_POINTER_LEAVE, -100000.0,
                                        -100000.0);
        }
        break;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (pl && pl->client_frame && wParam == HTMAXBUTTON) {
            if (!pl->captured_buttons && frame_hit(pl, hwnd, lParam) == HTMAXBUTTON) {
                SetCapture(hwnd);
                if (GetCapture() == hwnd)
                    pl->maximize_command = IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE;
            }
            return 0;
        }
        break;
    case WM_NCLBUTTONUP:
        if (pl && pl->maximize_command) {
            finish_maximize(pl, hwnd, lParam);
            return 0;
        }
        if (pl && pl->client_frame && wParam == HTMAXBUTTON)
            return 0;
        break;
    case WM_SIZING:
        if (pl)
            pl->resizing = true;
        break;
    case WM_EXITSIZEMOVE:
        if (pl) {
            pl->resizing = false;
            pl->force_paint = true;
        }
        break;

    case WM_CLOSE:
        /* The window object outlives the loop; teardown destroys it. */
        if (pl) {
            portico_window_emit_close();
            pl->running = false;
        }
        return 0;
    case WM_DESTROY:
        if (pl)
            pl->running = false;
        return 0;

    case WM_PAINT: {
        /* We draw through the DXGI swapchain, not GDI — but the region
         * must be validated or Windows keeps sending WM_PAINT and DWM marks
         * the window unresponsive. Flag a real frame: after a restore or
         * composition change the swapchain contents may be stale even when
         * ui reports no damage. */
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        if (pl)
            pl->force_paint = true;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1; /* the host repaints the client area */

    case WM_GETOBJECT: {
        /* The accessibility transport's entry point: UIA asks the window for its
         * provider here. Returns true only when this is the accessibility
         * request, so every other object query still reaches DefWindowProcW. */
        LRESULT a11y_rc = 0;
        if (portico_window_a11y__win32_getobject(hwnd, wParam, lParam, &a11y_rc))
            return a11y_rc;
        break;
    }

    case WM_SIZE:
        /* The hidden CW_USEDEFAULT rectangle is only a suggestion. */
        if (!pl || !pl->hwnd)
            break;
        if (wParam == SIZE_MINIMIZED)
            pl->minimized = true;
        else
            w32_sync_client(pl, hwnd);
        return 0;

    case WM_SETFOCUS:
        if (pl) {
            portico_window_emit_focus(true);
            update_mods(pl);
        }
        break;
    case WM_KILLFOCUS:
        if (pl) {
            w32_release_pointer_lock(pl);
            cancel_buttons(pl);
            ime_end(pl);
            /* Invalidate an abandoned preedit even if the host filtered
             * its final update. Already committed text stays queued. */
            portico_window_clear_preedit(&pl->acc);
            if (pl->acc.mods)
                portico_window_emit_modifiers(&pl->acc, 0);
            portico_window_clear_held_keys(&pl->acc.key_state, &pl->acc.mods);
            portico_window_emit_focus(false);
        }
        break;

    case WM_DISPLAYCHANGE: {
        if (!pl)
            break;
        pl->refresh_ns = w32_query_refresh_ns(hwnd);
        pl->force_paint = true;
        return 0;
    }

    case WM_WINDOWPOSCHANGED: {
        if (pl) {
            int64_t new_refresh = w32_query_refresh_ns(hwnd);
            if (new_refresh > 0 && new_refresh != pl->refresh_ns) {
                pl->refresh_ns = new_refresh;
            }
        }
        break;
    }

    case WM_DPICHANGED: {
        if (!pl || !HIWORD(wParam) || !lParam)
            break;
        /* SetWindowPos can deliver WM_GETMINMAXINFO and WM_SIZE before it
         * returns. Those messages and subsequent input need the new scale. */
        const float scale = (float)HIWORD(wParam) / 96.0f;
        if (pl->scale != scale) {
            pl->scale = scale;
            pl->resized = true;
            portico_window_emit_scale(scale);
        }
        const RECT *suggested = (const RECT *)lParam;
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        /* No WM_SIZE is required when the physical rectangle is unchanged. */
        w32_sync_client(pl, hwnd);
        pl->refresh_ns = w32_query_refresh_ns(hwnd);
        return 0;
    }

    case WM_GETMINMAXINFO: {
        if (!pl)
            break;
        MINMAXINFO *mmi = (MINMAXINFO *)lParam;
        UINT dpi = (UINT)lroundf(pl->scale * 96.0f);
        DWORD style = (DWORD)GetWindowLongW(hwnd, GWL_STYLE);
        DWORD exstyle = (DWORD)GetWindowLongW(hwnd, GWL_EXSTYLE);
        if (pl->client_frame && !pl->fullscreen) {
            MONITORINFO mi = {.cbSize = sizeof mi};
            if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
                mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            }
        }
        /* Track sizes are window (not client) sizes: grow the logical
         * client bound by the frame at the current DPI. */
        if (pl->min_w > 0 || pl->min_h > 0) {
            RECT r = {0, 0, (LONG)lroundf(pl->min_w * pl->scale),
                      (LONG)lroundf(pl->min_h * pl->scale)};
            if (!pl->client_frame)
                AdjustWindowRectExForDpi(&r, style, FALSE, exstyle, dpi);
            if (pl->min_w > 0)
                mmi->ptMinTrackSize.x = r.right - r.left;
            if (pl->min_h > 0)
                mmi->ptMinTrackSize.y = r.bottom - r.top;
        }
        if (pl->max_w > 0 || pl->max_h > 0) {
            RECT r = {0, 0, (LONG)lroundf(pl->max_w * pl->scale),
                      (LONG)lroundf(pl->max_h * pl->scale)};
            if (!pl->client_frame)
                AdjustWindowRectExForDpi(&r, style, FALSE, exstyle, dpi);
            if (pl->max_w > 0)
                mmi->ptMaxTrackSize.x = r.right - r.left;
            if (pl->max_h > 0)
                mmi->ptMaxTrackSize.y = r.bottom - r.top;
        }
        return 0;
    }

    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            SetCursor(pl && pl->pointer_locked ? nullptr
                                               : w32_current_cursor(portico_window_cursor_current(),
                                                                    pl ? pl->scale : 1.f));
            return TRUE;
        }
        break; /* non-client areas keep the default frame cursors */

    case WM_INPUT:
        if (pl && pl->pointer_locked) {
            RAWINPUT ri = {};
            UINT size = sizeof ri;
            if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) !=
                    (UINT)-1 &&
                ri.header.dwType == RIM_TYPEMOUSE &&
                !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                if (ri.data.mouse.lLastX != 0 || ri.data.mouse.lLastY != 0)
                    portico_window_emit_pointer_delta((double)ri.data.mouse.lLastX,
                                                      (double)ri.data.mouse.lLastY);
            }
        }
        break;

    case WM_MOUSEMOVE:
        if (pl) {
            pl->maximize_hover = false;
            POINT point = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            portico_window_event_type type = PORTICO_WINDOW_EVENT_POINTER_MOVE;
            if (!pl->cursor_inside) {
                RECT client;
                if (GetClientRect(hwnd, &client) && PtInRect(&client, point)) {
                    type = PORTICO_WINDOW_EVENT_POINTER_ENTER;
                    pl->cursor_inside = true;
                    w32_apply_cursor(portico_window_cursor_current());
                }
            }
            if (pl->cursor_inside && !pl->tracking_leave) {
                TRACKMOUSEEVENT tme = {sizeof tme, TME_LEAVE, hwnd, 0};
                pl->tracking_leave = TrackMouseEvent(&tme) != FALSE;
            }
            portico_window_emit_pointer(&pl->acc, type, point.x / (double)pl->scale,
                                        point.y / (double)pl->scale);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (pl) {
            pl->tracking_leave = false;
            pl->cursor_inside = false;
            if (!pl->maximize_hover)
                portico_window_emit_pointer(&pl->acc, PORTICO_WINDOW_EVENT_POINTER_LEAVE, -100000.0,
                                            -100000.0);
        }
        return 0;

    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        if (pl)
            on_mouse_button(pl, msg, wParam, lParam, true);
        return 0;
    case WM_LBUTTONUP:
        if (pl && pl->maximize_command) {
            /* Capture normally changes the release to a client message. */
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (ClientToScreen(hwnd, &pt))
                finish_maximize(pl, hwnd, MAKELPARAM(pt.x, pt.y));
            else
                cancel_buttons(pl);
            return 0;
        }
        [[fallthrough]];
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        if (pl)
            on_mouse_button(pl, msg, wParam, lParam, false);
        return 0;
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
        if (pl)
            cancel_buttons(pl);
        break;
    case WM_XBUTTONDOWN:
        if (pl)
            on_mouse_button(pl, msg, wParam, lParam, true);
        return TRUE;
    case WM_XBUTTONUP:
        if (pl)
            on_mouse_button(pl, msg, wParam, lParam, false);
        return TRUE;

    case WM_MOUSEWHEEL:
        if (pl)
            on_mouse_wheel(pl, wParam, false);
        return 0;
    case WM_MOUSEHWHEEL:
        if (pl)
            on_mouse_wheel(pl, wParam, true);
        return 0;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (pl)
            on_key(pl, wParam, lParam, true);
        break; /* DefWindowProc keeps Alt+F4 / system keys working */
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (pl)
            on_key(pl, wParam, lParam, false);
        break;

    case WM_CHAR:
        if (pl)
            on_char(pl, wParam);
        return 0;
    case WM_UNICHAR:
        if (wParam == UNICODE_NOCHAR)
            return TRUE;
        if (pl && !pl->ime_composing) {
            pl->pending_high_surrogate = 0;
            if (wParam <= 0x10ffff)
                portico_window_emit_text_cp(&pl->acc, (uint32_t)wParam);
        }
        return 0;

    case WM_IME_STARTCOMPOSITION:
        if (pl) {
            pl->pending_high_surrogate = 0;
            pl->ime_composing = true;
            w32_ime_update_position(pl);
        }
        /* ui renders the preedit itself; suppress the IME's default
         * composition string window (the candidate list still shows). */
        return 0;
    case WM_IME_COMPOSITION:
        if (pl) {
            if (lParam)
                ime_read_composition(pl, lParam);
            else
                ime_end(pl);
        }
        return 0;
    case WM_IME_ENDCOMPOSITION:
        if (pl)
            ime_end(pl);
        return 0;

    case WM_SETTINGCHANGE:
        /* Theme watch: re-read AppsUseLightTheme and fire the registered
         * callback on change (win32/theme.c owns the compare). Already on
         * the loop thread — no wakeup-seam detour needed. */
        portico_window_theme_win32__notify_setting_change();
        /* Accessibility preferences: same broadcast, same thread —
         * SPI_GETCLIENTAREAANIMATION / SPI_GETHIGHCONTRASTW / text metrics
         * re-read and fired on change (win32/a11y_prefs.c owns the
         * compare). */
        portico_window_a11y_prefs_win32__notify_setting_change();
        break;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
