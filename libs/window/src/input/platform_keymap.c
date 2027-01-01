/* platform_keymap.c — the one native-key → key-id policy (ADR-0202).
 * See platform_keymap.h for the rule; libs/window/tests/input/test_platform_keymap.c
 * pins it per platform and across platforms. */

#include "input/platform_keymap.h"

#include <portico/window/event.h>

int portico_window_key_from_char(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z')
        return (int)(cp - 'A' + 'a');
    if (cp >= 0x20 && cp <= 0x7e)
        return (int)cp;
    return 0;
}

/* ---- Android (KeyEvent key codes) ---------------------------------- */

int portico_window_key_from_android(uint32_t keycode, uint32_t unmodified_char, bool num_lock) {
    switch (keycode) {
    case PORTICO_WINDOW_ANDROID_BACK:
        return 0; /* Android owns Back, including the system fallback. */
    case PORTICO_WINDOW_ANDROID_ESCAPE:
        return PORTICO_WINDOW_KEY_ESCAPE;
    case PORTICO_WINDOW_ANDROID_TAB:
        return PORTICO_WINDOW_KEY_TAB;
    case PORTICO_WINDOW_ANDROID_ENTER:
    case PORTICO_WINDOW_ANDROID_DPAD_CENTER:
    case PORTICO_WINDOW_ANDROID_NUMPAD_ENTER:
        return PORTICO_WINDOW_KEY_RETURN;
    case PORTICO_WINDOW_ANDROID_DEL:
        return PORTICO_WINDOW_KEY_BACKSPACE;
    case PORTICO_WINDOW_ANDROID_FORWARD_DEL:
        return PORTICO_WINDOW_KEY_DELETE;
    case PORTICO_WINDOW_ANDROID_DPAD_LEFT:
        return PORTICO_WINDOW_KEY_LEFT;
    case PORTICO_WINDOW_ANDROID_DPAD_RIGHT:
        return PORTICO_WINDOW_KEY_RIGHT;
    case PORTICO_WINDOW_ANDROID_DPAD_UP:
        return PORTICO_WINDOW_KEY_UP;
    case PORTICO_WINDOW_ANDROID_DPAD_DOWN:
        return PORTICO_WINDOW_KEY_DOWN;
    case PORTICO_WINDOW_ANDROID_MOVE_HOME:
        return PORTICO_WINDOW_KEY_HOME;
    case PORTICO_WINDOW_ANDROID_MOVE_END:
        return PORTICO_WINDOW_KEY_END;
    case PORTICO_WINDOW_ANDROID_NUMPAD_DOT:
        return num_lock ? '.' : PORTICO_WINDOW_KEY_DELETE;
    default:
        break;
    }
    if (keycode >= PORTICO_WINDOW_ANDROID_F1 && keycode <= PORTICO_WINDOW_ANDROID_F12)
        return PORTICO_WINDOW_KEY_F1 + (int)(keycode - PORTICO_WINDOW_ANDROID_F1);
    if (keycode >= PORTICO_WINDOW_ANDROID_NUMPAD_0 && keycode <= PORTICO_WINDOW_ANDROID_NUMPAD_9) {
        static const int navigation[10] = {
            [1] = PORTICO_WINDOW_KEY_END,  [2] = PORTICO_WINDOW_KEY_DOWN,
            [4] = PORTICO_WINDOW_KEY_LEFT, [6] = PORTICO_WINDOW_KEY_RIGHT,
            [7] = PORTICO_WINDOW_KEY_HOME, [8] = PORTICO_WINDOW_KEY_UP,
        };
        const unsigned digit = keycode - PORTICO_WINDOW_ANDROID_NUMPAD_0;
        return num_lock ? '0' + (int)digit : navigation[digit];
    }
    return portico_window_key_from_char(unmodified_char);
}

/* ---- Wayland (xkb keysyms) ----------------------------------------- */

static int key_from_xkb_named(uint32_t sym) {
    switch (sym) {
    case PORTICO_WINDOW_XKB_ESCAPE:
        return PORTICO_WINDOW_KEY_ESCAPE;
    case PORTICO_WINDOW_XKB_TAB:
    case PORTICO_WINDOW_XKB_ISO_LEFT_TAB:
    case PORTICO_WINDOW_XKB_KP_TAB:
        return PORTICO_WINDOW_KEY_TAB;
    case PORTICO_WINDOW_XKB_RETURN:
    case PORTICO_WINDOW_XKB_KP_ENTER:
        return PORTICO_WINDOW_KEY_RETURN;
    case PORTICO_WINDOW_XKB_BACKSPACE:
        return PORTICO_WINDOW_KEY_BACKSPACE;
    case PORTICO_WINDOW_XKB_DELETE:
    case PORTICO_WINDOW_XKB_KP_DELETE:
        return PORTICO_WINDOW_KEY_DELETE;
    case PORTICO_WINDOW_XKB_LEFT:
    case PORTICO_WINDOW_XKB_KP_LEFT:
        return PORTICO_WINDOW_KEY_LEFT;
    case PORTICO_WINDOW_XKB_RIGHT:
    case PORTICO_WINDOW_XKB_KP_RIGHT:
        return PORTICO_WINDOW_KEY_RIGHT;
    case PORTICO_WINDOW_XKB_UP:
    case PORTICO_WINDOW_XKB_KP_UP:
        return PORTICO_WINDOW_KEY_UP;
    case PORTICO_WINDOW_XKB_DOWN:
    case PORTICO_WINDOW_XKB_KP_DOWN:
        return PORTICO_WINDOW_KEY_DOWN;
    case PORTICO_WINDOW_XKB_HOME:
    case PORTICO_WINDOW_XKB_KP_HOME:
        return PORTICO_WINDOW_KEY_HOME;
    case PORTICO_WINDOW_XKB_END:
    case PORTICO_WINDOW_XKB_KP_END:
        return PORTICO_WINDOW_KEY_END;
    case PORTICO_WINDOW_XKB_KP_SPACE:
        return ' ';
    case PORTICO_WINDOW_XKB_KP_MULTIPLY:
        return '*';
    case PORTICO_WINDOW_XKB_KP_ADD:
        return '+';
    case PORTICO_WINDOW_XKB_KP_SEPARATOR:
        return ',';
    case PORTICO_WINDOW_XKB_KP_SUBTRACT:
        return '-';
    case PORTICO_WINDOW_XKB_KP_DECIMAL:
        return '.';
    case PORTICO_WINDOW_XKB_KP_DIVIDE:
        return '/';
    case PORTICO_WINDOW_XKB_KP_EQUAL:
        return '=';
    default:
        break;
    }
    if (sym >= PORTICO_WINDOW_XKB_KP_0 && sym <= PORTICO_WINDOW_XKB_KP_9)
        return (int)('0' + (sym - PORTICO_WINDOW_XKB_KP_0));
    if (sym >= PORTICO_WINDOW_XKB_F1 && sym <= PORTICO_WINDOW_XKB_F12)
        return PORTICO_WINDOW_KEY_F1 + (int)(sym - PORTICO_WINDOW_XKB_F1);
    return 0;
}

int portico_window_key_from_xkb(uint32_t level0, uint32_t effective) {
    bool keypad = level0 >= PORTICO_WINDOW_XKB_KP_FIRST && level0 <= PORTICO_WINDOW_XKB_KP_LAST;
    uint32_t sym = keypad ? effective : level0;
    int named = key_from_xkb_named(sym);
    if (named)
        return named;
    /* Latin-1 keysyms equal their codepoints; nothing else in the keysym
     * space is below 0x100. */
    return sym < 0x100 ? portico_window_key_from_char(sym) : 0;
}

/* ---- Win32 (virtual-key codes) ------------------------------------- */

int portico_window_key_from_win32(uint32_t vk, uint32_t unmodified_char) {
    switch (vk) {
    case PORTICO_WINDOW_VK_ESCAPE:
        return PORTICO_WINDOW_KEY_ESCAPE;
    case PORTICO_WINDOW_VK_TAB:
        return PORTICO_WINDOW_KEY_TAB;
    case PORTICO_WINDOW_VK_RETURN: /* main and keypad Enter share the code */
        return PORTICO_WINDOW_KEY_RETURN;
    case PORTICO_WINDOW_VK_BACK:
        return PORTICO_WINDOW_KEY_BACKSPACE;
    case PORTICO_WINDOW_VK_DELETE:
        return PORTICO_WINDOW_KEY_DELETE;
    case PORTICO_WINDOW_VK_LEFT:
        return PORTICO_WINDOW_KEY_LEFT;
    case PORTICO_WINDOW_VK_RIGHT:
        return PORTICO_WINDOW_KEY_RIGHT;
    case PORTICO_WINDOW_VK_UP:
        return PORTICO_WINDOW_KEY_UP;
    case PORTICO_WINDOW_VK_DOWN:
        return PORTICO_WINDOW_KEY_DOWN;
    case PORTICO_WINDOW_VK_HOME:
        return PORTICO_WINDOW_KEY_HOME;
    case PORTICO_WINDOW_VK_END:
        return PORTICO_WINDOW_KEY_END;
    case PORTICO_WINDOW_VK_MULTIPLY:
        return '*';
    case PORTICO_WINDOW_VK_ADD:
        return '+';
    case PORTICO_WINDOW_VK_SEPARATOR:
        return ',';
    case PORTICO_WINDOW_VK_SUBTRACT:
        return '-';
    case PORTICO_WINDOW_VK_DECIMAL:
        return '.';
    case PORTICO_WINDOW_VK_DIVIDE:
        return '/';
    default:
        break;
    }
    if (vk >= PORTICO_WINDOW_VK_NUMPAD0 && vk <= PORTICO_WINDOW_VK_NUMPAD9)
        return (int)('0' + (vk - PORTICO_WINDOW_VK_NUMPAD0));
    if (vk >= PORTICO_WINDOW_VK_F1 && vk <= PORTICO_WINDOW_VK_F12)
        return PORTICO_WINDOW_KEY_F1 + (int)(vk - PORTICO_WINDOW_VK_F1);
    if (unmodified_char & PORTICO_WINDOW_WIN32_DEAD_CHAR_BIT)
        return 0;
    return portico_window_key_from_char(unmodified_char);
}

/* ---- Cocoa (Apple hardware key codes) ------------------------------ */

int portico_window_key_from_mac(uint32_t keycode, uint32_t unmodified_char) {
    switch (keycode) {
    case PORTICO_WINDOW_MAC_ESCAPE:
        return PORTICO_WINDOW_KEY_ESCAPE;
    case PORTICO_WINDOW_MAC_TAB:
        return PORTICO_WINDOW_KEY_TAB;
    case PORTICO_WINDOW_MAC_RETURN:
    case PORTICO_WINDOW_MAC_KEYPAD_ENTER:
        return PORTICO_WINDOW_KEY_RETURN;
    case PORTICO_WINDOW_MAC_DELETE:
        return PORTICO_WINDOW_KEY_BACKSPACE;
    case PORTICO_WINDOW_MAC_FORWARD_DELETE:
        return PORTICO_WINDOW_KEY_DELETE;
    case PORTICO_WINDOW_MAC_LEFT:
        return PORTICO_WINDOW_KEY_LEFT;
    case PORTICO_WINDOW_MAC_RIGHT:
        return PORTICO_WINDOW_KEY_RIGHT;
    case PORTICO_WINDOW_MAC_UP:
        return PORTICO_WINDOW_KEY_UP;
    case PORTICO_WINDOW_MAC_DOWN:
        return PORTICO_WINDOW_KEY_DOWN;
    case PORTICO_WINDOW_MAC_HOME:
        return PORTICO_WINDOW_KEY_HOME;
    case PORTICO_WINDOW_MAC_END:
        return PORTICO_WINDOW_KEY_END;
    case PORTICO_WINDOW_MAC_F1:
        return PORTICO_WINDOW_KEY_F1;
    case PORTICO_WINDOW_MAC_F2:
        return PORTICO_WINDOW_KEY_F2;
    case PORTICO_WINDOW_MAC_F3:
        return PORTICO_WINDOW_KEY_F3;
    case PORTICO_WINDOW_MAC_F4:
        return PORTICO_WINDOW_KEY_F4;
    case PORTICO_WINDOW_MAC_F5:
        return PORTICO_WINDOW_KEY_F5;
    case PORTICO_WINDOW_MAC_F6:
        return PORTICO_WINDOW_KEY_F6;
    case PORTICO_WINDOW_MAC_F7:
        return PORTICO_WINDOW_KEY_F7;
    case PORTICO_WINDOW_MAC_F8:
        return PORTICO_WINDOW_KEY_F8;
    case PORTICO_WINDOW_MAC_F9:
        return PORTICO_WINDOW_KEY_F9;
    case PORTICO_WINDOW_MAC_F10:
        return PORTICO_WINDOW_KEY_F10;
    case PORTICO_WINDOW_MAC_F11:
        return PORTICO_WINDOW_KEY_F11;
    case PORTICO_WINDOW_MAC_F12:
        return PORTICO_WINDOW_KEY_F12;
    default:
        /* Keypad digits and operators produce their ASCII character; a Mac
         * keypad has no Num Lock, so there is no navigation reading. */
        return portico_window_key_from_char(unmodified_char);
    }
}

/* ---- Physical scancodes (ADR-0005) ---------------------------------- */

portico_window_scancode portico_window_scancode_from_evdev(uint32_t code) {
    switch (code) {
    case 1:
        return PORTICO_WINDOW_SCANCODE_ESCAPE;
    case 2:
        return PORTICO_WINDOW_SCANCODE_DIGIT_1;
    case 3:
        return PORTICO_WINDOW_SCANCODE_DIGIT_2;
    case 4:
        return PORTICO_WINDOW_SCANCODE_DIGIT_3;
    case 5:
        return PORTICO_WINDOW_SCANCODE_DIGIT_4;
    case 6:
        return PORTICO_WINDOW_SCANCODE_DIGIT_5;
    case 7:
        return PORTICO_WINDOW_SCANCODE_DIGIT_6;
    case 8:
        return PORTICO_WINDOW_SCANCODE_DIGIT_7;
    case 9:
        return PORTICO_WINDOW_SCANCODE_DIGIT_8;
    case 10:
        return PORTICO_WINDOW_SCANCODE_DIGIT_9;
    case 11:
        return PORTICO_WINDOW_SCANCODE_DIGIT_0;
    case 12:
        return PORTICO_WINDOW_SCANCODE_MINUS;
    case 13:
        return PORTICO_WINDOW_SCANCODE_EQUAL;
    case 14:
        return PORTICO_WINDOW_SCANCODE_BACKSPACE;
    case 15:
        return PORTICO_WINDOW_SCANCODE_TAB;
    case 16:
        return PORTICO_WINDOW_SCANCODE_KEY_Q;
    case 17:
        return PORTICO_WINDOW_SCANCODE_KEY_W;
    case 18:
        return PORTICO_WINDOW_SCANCODE_KEY_E;
    case 19:
        return PORTICO_WINDOW_SCANCODE_KEY_R;
    case 20:
        return PORTICO_WINDOW_SCANCODE_KEY_T;
    case 21:
        return PORTICO_WINDOW_SCANCODE_KEY_Y;
    case 22:
        return PORTICO_WINDOW_SCANCODE_KEY_U;
    case 23:
        return PORTICO_WINDOW_SCANCODE_KEY_I;
    case 24:
        return PORTICO_WINDOW_SCANCODE_KEY_O;
    case 25:
        return PORTICO_WINDOW_SCANCODE_KEY_P;
    case 26:
        return PORTICO_WINDOW_SCANCODE_BRACKET_LEFT;
    case 27:
        return PORTICO_WINDOW_SCANCODE_BRACKET_RIGHT;
    case 28:
        return PORTICO_WINDOW_SCANCODE_ENTER;
    case 29:
        return PORTICO_WINDOW_SCANCODE_CONTROL_LEFT;
    case 30:
        return PORTICO_WINDOW_SCANCODE_KEY_A;
    case 31:
        return PORTICO_WINDOW_SCANCODE_KEY_S;
    case 32:
        return PORTICO_WINDOW_SCANCODE_KEY_D;
    case 33:
        return PORTICO_WINDOW_SCANCODE_KEY_F;
    case 34:
        return PORTICO_WINDOW_SCANCODE_KEY_G;
    case 35:
        return PORTICO_WINDOW_SCANCODE_KEY_H;
    case 36:
        return PORTICO_WINDOW_SCANCODE_KEY_J;
    case 37:
        return PORTICO_WINDOW_SCANCODE_KEY_K;
    case 38:
        return PORTICO_WINDOW_SCANCODE_KEY_L;
    case 39:
        return PORTICO_WINDOW_SCANCODE_SEMICOLON;
    case 40:
        return PORTICO_WINDOW_SCANCODE_QUOTE;
    case 41:
        return PORTICO_WINDOW_SCANCODE_BACKQUOTE;
    case 42:
        return PORTICO_WINDOW_SCANCODE_SHIFT_LEFT;
    case 43:
        return PORTICO_WINDOW_SCANCODE_BACKSLASH;
    case 44:
        return PORTICO_WINDOW_SCANCODE_KEY_Z;
    case 45:
        return PORTICO_WINDOW_SCANCODE_KEY_X;
    case 46:
        return PORTICO_WINDOW_SCANCODE_KEY_C;
    case 47:
        return PORTICO_WINDOW_SCANCODE_KEY_V;
    case 48:
        return PORTICO_WINDOW_SCANCODE_KEY_B;
    case 49:
        return PORTICO_WINDOW_SCANCODE_KEY_N;
    case 50:
        return PORTICO_WINDOW_SCANCODE_KEY_M;
    case 51:
        return PORTICO_WINDOW_SCANCODE_COMMA;
    case 52:
        return PORTICO_WINDOW_SCANCODE_PERIOD;
    case 53:
        return PORTICO_WINDOW_SCANCODE_SLASH;
    case 54:
        return PORTICO_WINDOW_SCANCODE_SHIFT_RIGHT;
    case 55:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_MULTIPLY;
    case 56:
        return PORTICO_WINDOW_SCANCODE_ALT_LEFT;
    case 57:
        return PORTICO_WINDOW_SCANCODE_SPACE;
    case 59:
        return PORTICO_WINDOW_SCANCODE_F1;
    case 60:
        return PORTICO_WINDOW_SCANCODE_F2;
    case 61:
        return PORTICO_WINDOW_SCANCODE_F3;
    case 62:
        return PORTICO_WINDOW_SCANCODE_F4;
    case 63:
        return PORTICO_WINDOW_SCANCODE_F5;
    case 64:
        return PORTICO_WINDOW_SCANCODE_F6;
    case 65:
        return PORTICO_WINDOW_SCANCODE_F7;
    case 66:
        return PORTICO_WINDOW_SCANCODE_F8;
    case 67:
        return PORTICO_WINDOW_SCANCODE_F9;
    case 68:
        return PORTICO_WINDOW_SCANCODE_F10;
    case 71:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_7;
    case 72:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_8;
    case 73:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_9;
    case 74:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_SUBTRACT;
    case 75:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_4;
    case 76:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_5;
    case 77:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_6;
    case 78:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_ADD;
    case 79:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_1;
    case 80:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_2;
    case 81:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_3;
    case 82:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_0;
    case 83:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_DECIMAL;
    case 87:
        return PORTICO_WINDOW_SCANCODE_F11;
    case 88:
        return PORTICO_WINDOW_SCANCODE_F12;
    case 96:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_ENTER;
    case 97:
        return PORTICO_WINDOW_SCANCODE_CONTROL_RIGHT;
    case 98:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_DIVIDE;
    case 100:
        return PORTICO_WINDOW_SCANCODE_ALT_RIGHT;
    case 102:
        return PORTICO_WINDOW_SCANCODE_HOME;
    case 103:
        return PORTICO_WINDOW_SCANCODE_ARROW_UP;
    case 104:
        return PORTICO_WINDOW_SCANCODE_PAGE_UP;
    case 105:
        return PORTICO_WINDOW_SCANCODE_ARROW_LEFT;
    case 106:
        return PORTICO_WINDOW_SCANCODE_ARROW_RIGHT;
    case 107:
        return PORTICO_WINDOW_SCANCODE_END;
    case 108:
        return PORTICO_WINDOW_SCANCODE_ARROW_DOWN;
    case 109:
        return PORTICO_WINDOW_SCANCODE_PAGE_DOWN;
    case 110:
        return PORTICO_WINDOW_SCANCODE_INSERT;
    case 111:
        return PORTICO_WINDOW_SCANCODE_DELETE;
    case 125:
        return PORTICO_WINDOW_SCANCODE_META_LEFT;
    case 126:
        return PORTICO_WINDOW_SCANCODE_META_RIGHT;
    default:
        return PORTICO_WINDOW_SCANCODE_NONE;
    }
}

portico_window_scancode portico_window_scancode_from_win32(uint32_t scancode, bool extended) {
    if (extended) {
        switch (scancode) {
        case 0x1c:
            return PORTICO_WINDOW_SCANCODE_NUMPAD_ENTER;
        case 0x1d:
            return PORTICO_WINDOW_SCANCODE_CONTROL_RIGHT;
        case 0x35:
            return PORTICO_WINDOW_SCANCODE_NUMPAD_DIVIDE;
        case 0x38:
            return PORTICO_WINDOW_SCANCODE_ALT_RIGHT;
        case 0x47:
            return PORTICO_WINDOW_SCANCODE_HOME;
        case 0x48:
            return PORTICO_WINDOW_SCANCODE_ARROW_UP;
        case 0x49:
            return PORTICO_WINDOW_SCANCODE_PAGE_UP;
        case 0x4b:
            return PORTICO_WINDOW_SCANCODE_ARROW_LEFT;
        case 0x4d:
            return PORTICO_WINDOW_SCANCODE_ARROW_RIGHT;
        case 0x4f:
            return PORTICO_WINDOW_SCANCODE_END;
        case 0x50:
            return PORTICO_WINDOW_SCANCODE_ARROW_DOWN;
        case 0x51:
            return PORTICO_WINDOW_SCANCODE_PAGE_DOWN;
        case 0x52:
            return PORTICO_WINDOW_SCANCODE_INSERT;
        case 0x53:
            return PORTICO_WINDOW_SCANCODE_DELETE;
        case 0x5b:
            return PORTICO_WINDOW_SCANCODE_META_LEFT;
        case 0x5c:
            return PORTICO_WINDOW_SCANCODE_META_RIGHT;
        default:
            return PORTICO_WINDOW_SCANCODE_NONE;
        }
    }
    if (scancode >= 1 && scancode <= 88)
        return portico_window_scancode_from_evdev(scancode);
    return PORTICO_WINDOW_SCANCODE_NONE;
}

portico_window_scancode portico_window_scancode_from_mac(uint32_t keycode) {
    switch (keycode) {
    case 0x00:
        return PORTICO_WINDOW_SCANCODE_KEY_A;
    case 0x01:
        return PORTICO_WINDOW_SCANCODE_KEY_S;
    case 0x02:
        return PORTICO_WINDOW_SCANCODE_KEY_D;
    case 0x03:
        return PORTICO_WINDOW_SCANCODE_KEY_F;
    case 0x04:
        return PORTICO_WINDOW_SCANCODE_KEY_H;
    case 0x05:
        return PORTICO_WINDOW_SCANCODE_KEY_G;
    case 0x06:
        return PORTICO_WINDOW_SCANCODE_KEY_Z;
    case 0x07:
        return PORTICO_WINDOW_SCANCODE_KEY_X;
    case 0x08:
        return PORTICO_WINDOW_SCANCODE_KEY_C;
    case 0x09:
        return PORTICO_WINDOW_SCANCODE_KEY_V;
    case 0x0b:
        return PORTICO_WINDOW_SCANCODE_KEY_B;
    case 0x0c:
        return PORTICO_WINDOW_SCANCODE_KEY_Q;
    case 0x0d:
        return PORTICO_WINDOW_SCANCODE_KEY_W;
    case 0x0e:
        return PORTICO_WINDOW_SCANCODE_KEY_E;
    case 0x0f:
        return PORTICO_WINDOW_SCANCODE_KEY_R;
    case 0x10:
        return PORTICO_WINDOW_SCANCODE_KEY_Y;
    case 0x11:
        return PORTICO_WINDOW_SCANCODE_KEY_T;
    case 0x12:
        return PORTICO_WINDOW_SCANCODE_DIGIT_1;
    case 0x13:
        return PORTICO_WINDOW_SCANCODE_DIGIT_2;
    case 0x14:
        return PORTICO_WINDOW_SCANCODE_DIGIT_3;
    case 0x15:
        return PORTICO_WINDOW_SCANCODE_DIGIT_4;
    case 0x16:
        return PORTICO_WINDOW_SCANCODE_DIGIT_6;
    case 0x17:
        return PORTICO_WINDOW_SCANCODE_DIGIT_5;
    case 0x18:
        return PORTICO_WINDOW_SCANCODE_EQUAL;
    case 0x19:
        return PORTICO_WINDOW_SCANCODE_DIGIT_9;
    case 0x1a:
        return PORTICO_WINDOW_SCANCODE_DIGIT_7;
    case 0x1b:
        return PORTICO_WINDOW_SCANCODE_MINUS;
    case 0x1c:
        return PORTICO_WINDOW_SCANCODE_DIGIT_8;
    case 0x1d:
        return PORTICO_WINDOW_SCANCODE_DIGIT_0;
    case 0x1e:
        return PORTICO_WINDOW_SCANCODE_BRACKET_RIGHT;
    case 0x1f:
        return PORTICO_WINDOW_SCANCODE_KEY_O;
    case 0x20:
        return PORTICO_WINDOW_SCANCODE_KEY_U;
    case 0x21:
        return PORTICO_WINDOW_SCANCODE_BRACKET_LEFT;
    case 0x22:
        return PORTICO_WINDOW_SCANCODE_KEY_I;
    case 0x23:
        return PORTICO_WINDOW_SCANCODE_KEY_P;
    case 0x24:
        return PORTICO_WINDOW_SCANCODE_ENTER;
    case 0x25:
        return PORTICO_WINDOW_SCANCODE_KEY_L;
    case 0x26:
        return PORTICO_WINDOW_SCANCODE_KEY_J;
    case 0x27:
        return PORTICO_WINDOW_SCANCODE_QUOTE;
    case 0x28:
        return PORTICO_WINDOW_SCANCODE_KEY_K;
    case 0x29:
        return PORTICO_WINDOW_SCANCODE_SEMICOLON;
    case 0x2a:
        return PORTICO_WINDOW_SCANCODE_BACKSLASH;
    case 0x2b:
        return PORTICO_WINDOW_SCANCODE_COMMA;
    case 0x2c:
        return PORTICO_WINDOW_SCANCODE_SLASH;
    case 0x2d:
        return PORTICO_WINDOW_SCANCODE_KEY_N;
    case 0x2e:
        return PORTICO_WINDOW_SCANCODE_KEY_M;
    case 0x2f:
        return PORTICO_WINDOW_SCANCODE_PERIOD;
    case 0x30:
        return PORTICO_WINDOW_SCANCODE_TAB;
    case 0x31:
        return PORTICO_WINDOW_SCANCODE_SPACE;
    case 0x32:
        return PORTICO_WINDOW_SCANCODE_BACKQUOTE;
    case 0x33:
        return PORTICO_WINDOW_SCANCODE_BACKSPACE;
    case 0x35:
        return PORTICO_WINDOW_SCANCODE_ESCAPE;
    case 0x36:
        return PORTICO_WINDOW_SCANCODE_META_RIGHT;
    case 0x37:
        return PORTICO_WINDOW_SCANCODE_META_LEFT;
    case 0x38:
        return PORTICO_WINDOW_SCANCODE_SHIFT_LEFT;
    case 0x3a:
        return PORTICO_WINDOW_SCANCODE_ALT_LEFT;
    case 0x3b:
        return PORTICO_WINDOW_SCANCODE_CONTROL_LEFT;
    case 0x3c:
        return PORTICO_WINDOW_SCANCODE_SHIFT_RIGHT;
    case 0x3d:
        return PORTICO_WINDOW_SCANCODE_ALT_RIGHT;
    case 0x3e:
        return PORTICO_WINDOW_SCANCODE_CONTROL_RIGHT;
    case 0x41:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_DECIMAL;
    case 0x43:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_MULTIPLY;
    case 0x45:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_ADD;
    case 0x4b:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_DIVIDE;
    case 0x4c:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_ENTER;
    case 0x4e:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_SUBTRACT;
    case 0x52:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_0;
    case 0x53:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_1;
    case 0x54:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_2;
    case 0x55:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_3;
    case 0x56:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_4;
    case 0x57:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_5;
    case 0x58:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_6;
    case 0x59:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_7;
    case 0x5b:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_8;
    case 0x5c:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_9;
    case 0x60:
        return PORTICO_WINDOW_SCANCODE_F5;
    case 0x61:
        return PORTICO_WINDOW_SCANCODE_F6;
    case 0x62:
        return PORTICO_WINDOW_SCANCODE_F7;
    case 0x63:
        return PORTICO_WINDOW_SCANCODE_F3;
    case 0x64:
        return PORTICO_WINDOW_SCANCODE_F8;
    case 0x65:
        return PORTICO_WINDOW_SCANCODE_F9;
    case 0x67:
        return PORTICO_WINDOW_SCANCODE_F11;
    case 0x6d:
        return PORTICO_WINDOW_SCANCODE_F10;
    case 0x6f:
        return PORTICO_WINDOW_SCANCODE_F12;
    case 0x72:
        return PORTICO_WINDOW_SCANCODE_INSERT;
    case 0x73:
        return PORTICO_WINDOW_SCANCODE_HOME;
    case 0x74:
        return PORTICO_WINDOW_SCANCODE_PAGE_UP;
    case 0x75:
        return PORTICO_WINDOW_SCANCODE_DELETE;
    case 0x76:
        return PORTICO_WINDOW_SCANCODE_F4;
    case 0x77:
        return PORTICO_WINDOW_SCANCODE_END;
    case 0x78:
        return PORTICO_WINDOW_SCANCODE_F2;
    case 0x79:
        return PORTICO_WINDOW_SCANCODE_PAGE_DOWN;
    case 0x7a:
        return PORTICO_WINDOW_SCANCODE_F1;
    case 0x7b:
        return PORTICO_WINDOW_SCANCODE_ARROW_LEFT;
    case 0x7c:
        return PORTICO_WINDOW_SCANCODE_ARROW_RIGHT;
    case 0x7d:
        return PORTICO_WINDOW_SCANCODE_ARROW_DOWN;
    case 0x7e:
        return PORTICO_WINDOW_SCANCODE_ARROW_UP;
    default:
        return PORTICO_WINDOW_SCANCODE_NONE;
    }
}

portico_window_scancode portico_window_scancode_from_android(uint32_t keycode) {
    if (keycode >= 29 && keycode <= 54)
        return (portico_window_scancode)(PORTICO_WINDOW_SCANCODE_KEY_A + (keycode - 29));
    if (keycode >= 7 && keycode <= 16)
        return (portico_window_scancode)(PORTICO_WINDOW_SCANCODE_DIGIT_0 + (keycode - 7));
    if (keycode >= 131 && keycode <= 142)
        return (portico_window_scancode)(PORTICO_WINDOW_SCANCODE_F1 + (keycode - 131));
    if (keycode >= 144 && keycode <= 153)
        return (portico_window_scancode)(PORTICO_WINDOW_SCANCODE_NUMPAD_0 + (keycode - 144));
    switch (keycode) {
    case 19:
        return PORTICO_WINDOW_SCANCODE_ARROW_UP;
    case 20:
        return PORTICO_WINDOW_SCANCODE_ARROW_DOWN;
    case 21:
        return PORTICO_WINDOW_SCANCODE_ARROW_LEFT;
    case 22:
        return PORTICO_WINDOW_SCANCODE_ARROW_RIGHT;
    case 55:
        return PORTICO_WINDOW_SCANCODE_COMMA;
    case 56:
        return PORTICO_WINDOW_SCANCODE_PERIOD;
    case 57:
        return PORTICO_WINDOW_SCANCODE_ALT_LEFT;
    case 58:
        return PORTICO_WINDOW_SCANCODE_ALT_RIGHT;
    case 59:
        return PORTICO_WINDOW_SCANCODE_SHIFT_LEFT;
    case 60:
        return PORTICO_WINDOW_SCANCODE_SHIFT_RIGHT;
    case 61:
        return PORTICO_WINDOW_SCANCODE_TAB;
    case 62:
        return PORTICO_WINDOW_SCANCODE_SPACE;
    case 66:
        return PORTICO_WINDOW_SCANCODE_ENTER;
    case 67:
        return PORTICO_WINDOW_SCANCODE_BACKSPACE;
    case 68:
        return PORTICO_WINDOW_SCANCODE_BACKQUOTE;
    case 69:
        return PORTICO_WINDOW_SCANCODE_MINUS;
    case 70:
        return PORTICO_WINDOW_SCANCODE_EQUAL;
    case 71:
        return PORTICO_WINDOW_SCANCODE_BRACKET_LEFT;
    case 72:
        return PORTICO_WINDOW_SCANCODE_BRACKET_RIGHT;
    case 73:
        return PORTICO_WINDOW_SCANCODE_BACKSLASH;
    case 74:
        return PORTICO_WINDOW_SCANCODE_SEMICOLON;
    case 75:
        return PORTICO_WINDOW_SCANCODE_QUOTE;
    case 76:
        return PORTICO_WINDOW_SCANCODE_SLASH;
    case 92:
        return PORTICO_WINDOW_SCANCODE_PAGE_UP;
    case 93:
        return PORTICO_WINDOW_SCANCODE_PAGE_DOWN;
    case 111:
        return PORTICO_WINDOW_SCANCODE_ESCAPE;
    case 112:
        return PORTICO_WINDOW_SCANCODE_DELETE;
    case 113:
        return PORTICO_WINDOW_SCANCODE_CONTROL_LEFT;
    case 114:
        return PORTICO_WINDOW_SCANCODE_CONTROL_RIGHT;
    case 117:
        return PORTICO_WINDOW_SCANCODE_META_LEFT;
    case 118:
        return PORTICO_WINDOW_SCANCODE_META_RIGHT;
    case 122:
        return PORTICO_WINDOW_SCANCODE_HOME;
    case 123:
        return PORTICO_WINDOW_SCANCODE_END;
    case 124:
        return PORTICO_WINDOW_SCANCODE_INSERT;
    case 154:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_DIVIDE;
    case 155:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_MULTIPLY;
    case 156:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_SUBTRACT;
    case 157:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_ADD;
    case 158:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_DECIMAL;
    case 160:
        return PORTICO_WINDOW_SCANCODE_NUMPAD_ENTER;
    default:
        return PORTICO_WINDOW_SCANCODE_NONE;
    }
}
