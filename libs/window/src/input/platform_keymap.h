/* platform_keymap.h — native key → Portico key id, for every backend (ADR-0202).
 *
 * The keyboard half of the input vocabulary (PORTICO_WINDOW_KEY_*, see
 * <portico/window/event.h>) is a policy every backend must apply identically:
 * which native keys get an id, and which id. Each backend used to decide that
 * in its own switch, and the three switches disagreed (Win32 leaked raw
 * virtual-key codes — Numpad 1 arrived as 'a', Page Up as '!'; Cocoa kept
 * Shift in the character, so Shift+A arrived as 'A'; Wayland dropped keypad
 * Enter). This TU is the one place that decision lives, tested headlessly on
 * every platform (libs/window/tests/input/test_platform_keymap.c).
 *
 * The rule, the same on every platform:
 *
 *   1. Named keys map from the native key code to their PORTICO_WINDOW_KEY_*
 *      sentinel. Keypad Enter is RETURN; keypad navigation keys (Num Lock off)
 *      are the navigation sentinels; keypad digits and operators are their
 *      ASCII characters.
 *   2. Every other key maps from the character it produces with no modifiers
 *      in the active layout: printable ASCII (0x20-0x7E) is its id, with
 *      letters folded to lowercase ('a', never 'A'). Anything else — a dead
 *      key, a non-ASCII character, a key with no character — has no id and
 *      produces no key event (its text still arrives as committed text).
 *
 * The backend's only job is to read the native code and the unmodified
 * character from its platform and pass them in. The numeric constants below
 * are published platform ABI; each backend pins them against its own platform
 * header with static_assert, so a typo here cannot survive a build of the
 * backend it would break.
 *
 * Pure and dependency-free: no platform headers, no allocation.
 */
#ifndef PORTICO_WINDOW_PLATFORM_KEYMAP_H
#define PORTICO_WINDOW_PLATFORM_KEYMAP_H

#include <portico/window/event.h>
#include <stdint.h>

/* ------------------------------------------------------------------ */
/*  Native constants (pinned by each backend against its own headers)  */
/* ------------------------------------------------------------------ */

/* xkbcommon keysyms (<xkbcommon/xkbcommon-keysyms.h>); pinned in wayland/seat.c. */
typedef enum portico_window_xkb_sym : uint32_t {
    PORTICO_WINDOW_XKB_BACKSPACE = 0xff08,
    PORTICO_WINDOW_XKB_TAB = 0xff09,
    PORTICO_WINDOW_XKB_RETURN = 0xff0d,
    PORTICO_WINDOW_XKB_ESCAPE = 0xff1b,
    PORTICO_WINDOW_XKB_HOME = 0xff50,
    PORTICO_WINDOW_XKB_LEFT = 0xff51,
    PORTICO_WINDOW_XKB_UP = 0xff52,
    PORTICO_WINDOW_XKB_RIGHT = 0xff53,
    PORTICO_WINDOW_XKB_DOWN = 0xff54,
    PORTICO_WINDOW_XKB_END = 0xff57,
    PORTICO_WINDOW_XKB_DELETE = 0xffff,
    PORTICO_WINDOW_XKB_ISO_LEFT_TAB = 0xfe20,
    PORTICO_WINDOW_XKB_KP_FIRST = 0xff80, /* XKB_KEY_KP_Space: start of the keypad block */
    PORTICO_WINDOW_XKB_KP_SPACE = 0xff80,
    PORTICO_WINDOW_XKB_KP_TAB = 0xff89,
    PORTICO_WINDOW_XKB_KP_ENTER = 0xff8d,
    PORTICO_WINDOW_XKB_KP_HOME = 0xff95,
    PORTICO_WINDOW_XKB_KP_LEFT = 0xff96,
    PORTICO_WINDOW_XKB_KP_UP = 0xff97,
    PORTICO_WINDOW_XKB_KP_RIGHT = 0xff98,
    PORTICO_WINDOW_XKB_KP_DOWN = 0xff99,
    PORTICO_WINDOW_XKB_KP_END = 0xff9c,
    PORTICO_WINDOW_XKB_KP_DELETE = 0xff9f,
    PORTICO_WINDOW_XKB_KP_EQUAL = 0xffbd,
    PORTICO_WINDOW_XKB_KP_MULTIPLY = 0xffaa,
    PORTICO_WINDOW_XKB_KP_ADD = 0xffab,
    PORTICO_WINDOW_XKB_KP_SEPARATOR = 0xffac,
    PORTICO_WINDOW_XKB_KP_SUBTRACT = 0xffad,
    PORTICO_WINDOW_XKB_KP_DECIMAL = 0xffae,
    PORTICO_WINDOW_XKB_KP_DIVIDE = 0xffaf,
    PORTICO_WINDOW_XKB_KP_0 = 0xffb0, /* KP_0 … KP_9 are contiguous */
    PORTICO_WINDOW_XKB_KP_9 = 0xffb9,
    PORTICO_WINDOW_XKB_KP_LAST = 0xffbd, /* XKB_KEY_KP_Equal: end of the keypad block */
    PORTICO_WINDOW_XKB_F1 = 0xffbe,      /* F1 … F12 are contiguous */
    PORTICO_WINDOW_XKB_F12 = 0xffc9,
} portico_window_xkb_sym;

/* Win32 virtual-key codes (<winuser.h>); pinned in win32/events.c. */
typedef enum portico_window_win32_vk : uint32_t {
    PORTICO_WINDOW_VK_BACK = 0x08,
    PORTICO_WINDOW_VK_TAB = 0x09,
    PORTICO_WINDOW_VK_RETURN = 0x0d,
    PORTICO_WINDOW_VK_ESCAPE = 0x1b,
    PORTICO_WINDOW_VK_END = 0x23,
    PORTICO_WINDOW_VK_HOME = 0x24,
    PORTICO_WINDOW_VK_LEFT = 0x25,
    PORTICO_WINDOW_VK_UP = 0x26,
    PORTICO_WINDOW_VK_RIGHT = 0x27,
    PORTICO_WINDOW_VK_DOWN = 0x28,
    PORTICO_WINDOW_VK_DELETE = 0x2e,
    PORTICO_WINDOW_VK_NUMPAD0 = 0x60, /* NUMPAD0 … NUMPAD9 are contiguous */
    PORTICO_WINDOW_VK_NUMPAD9 = 0x69,
    PORTICO_WINDOW_VK_MULTIPLY = 0x6a,
    PORTICO_WINDOW_VK_ADD = 0x6b,
    PORTICO_WINDOW_VK_SEPARATOR = 0x6c,
    PORTICO_WINDOW_VK_SUBTRACT = 0x6d,
    PORTICO_WINDOW_VK_DECIMAL = 0x6e,
    PORTICO_WINDOW_VK_DIVIDE = 0x6f,
    PORTICO_WINDOW_VK_F1 = 0x70, /* F1 … F12 are contiguous */
    PORTICO_WINDOW_VK_F12 = 0x7b,
} portico_window_win32_vk;

/* MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) sets the top bit for a dead key. */
#define PORTICO_WINDOW_WIN32_DEAD_CHAR_BIT 0x80000000u

/* Apple hardware key codes (kVK_* in <HIToolbox/Events.h>); pinned in cocoa/view.m. */
typedef enum portico_window_mac_keycode : uint32_t {
    PORTICO_WINDOW_MAC_RETURN = 0x24,
    PORTICO_WINDOW_MAC_TAB = 0x30,
    PORTICO_WINDOW_MAC_DELETE = 0x33, /* backspace */
    PORTICO_WINDOW_MAC_ESCAPE = 0x35,
    PORTICO_WINDOW_MAC_KEYPAD_ENTER = 0x4c,
    PORTICO_WINDOW_MAC_F5 = 0x60,
    PORTICO_WINDOW_MAC_F6 = 0x61,
    PORTICO_WINDOW_MAC_F7 = 0x62,
    PORTICO_WINDOW_MAC_F3 = 0x63,
    PORTICO_WINDOW_MAC_F8 = 0x64,
    PORTICO_WINDOW_MAC_F9 = 0x65,
    PORTICO_WINDOW_MAC_F11 = 0x67,
    PORTICO_WINDOW_MAC_F10 = 0x6d,
    PORTICO_WINDOW_MAC_F12 = 0x6f,
    PORTICO_WINDOW_MAC_HOME = 0x73,
    PORTICO_WINDOW_MAC_FORWARD_DELETE = 0x75,
    PORTICO_WINDOW_MAC_F4 = 0x76,
    PORTICO_WINDOW_MAC_END = 0x77,
    PORTICO_WINDOW_MAC_F2 = 0x78,
    PORTICO_WINDOW_MAC_F1 = 0x7a,
    PORTICO_WINDOW_MAC_LEFT = 0x7b,
    PORTICO_WINDOW_MAC_RIGHT = 0x7c,
    PORTICO_WINDOW_MAC_DOWN = 0x7d,
    PORTICO_WINDOW_MAC_UP = 0x7e,
} portico_window_mac_keycode;

/* Android key codes (<android/keycodes.h>), pinned in android/keyboard.c. */
typedef enum portico_window_android_keycode : uint32_t {
    PORTICO_WINDOW_ANDROID_BACK = 4,
    PORTICO_WINDOW_ANDROID_DPAD_UP = 19,
    PORTICO_WINDOW_ANDROID_DPAD_DOWN = 20,
    PORTICO_WINDOW_ANDROID_DPAD_LEFT = 21,
    PORTICO_WINDOW_ANDROID_DPAD_RIGHT = 22,
    PORTICO_WINDOW_ANDROID_DPAD_CENTER = 23,
    PORTICO_WINDOW_ANDROID_TAB = 61,
    PORTICO_WINDOW_ANDROID_ENTER = 66,
    PORTICO_WINDOW_ANDROID_DEL = 67,
    PORTICO_WINDOW_ANDROID_ESCAPE = 111,
    PORTICO_WINDOW_ANDROID_FORWARD_DEL = 112,
    PORTICO_WINDOW_ANDROID_MOVE_HOME = 122,
    PORTICO_WINDOW_ANDROID_MOVE_END = 123,
    PORTICO_WINDOW_ANDROID_F1 = 131,
    PORTICO_WINDOW_ANDROID_F12 = 142,
    PORTICO_WINDOW_ANDROID_NUMPAD_0 = 144,
    PORTICO_WINDOW_ANDROID_NUMPAD_9 = 153,
    PORTICO_WINDOW_ANDROID_NUMPAD_DOT = 158,
    PORTICO_WINDOW_ANDROID_NUMPAD_ENTER = 160,
} portico_window_android_keycode;

/* ------------------------------------------------------------------ */
/*  Mapping                                                            */
/* ------------------------------------------------------------------ */

/* Rule 2: the key id of a key whose unmodified character is `cp` — printable
 * ASCII, letters lowercased — or 0 when `cp` has no id. */
[[nodiscard]] int portico_window_key_from_char(uint32_t cp);

/* Wayland. `level0` is the key's level-0 keysym in its active layout (the
 * unmodified one); `effective` is the keysym the current modifier state
 * produces. Keypad keys follow `effective`, so Num Lock decides between digit
 * and navigation exactly as it does on Win32; every other key follows
 * `level0`, so press and release agree on the id whatever the modifiers did
 * in between. */
[[nodiscard]] int portico_window_key_from_xkb(uint32_t level0, uint32_t effective);

/* Win32. `vk` is the message's virtual-key code; `unmodified_char` is
 * MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) (top bit set for a dead key). */
[[nodiscard]] int portico_window_key_from_win32(uint32_t vk, uint32_t unmodified_char);

/* Cocoa. `keycode` is -[NSEvent keyCode]; `unmodified_char` is the single
 * UTF-16 unit of [event charactersByApplyingModifiers:0], or 0 when that
 * string is not exactly one unit long. */
[[nodiscard]] int portico_window_key_from_mac(uint32_t keycode, uint32_t unmodified_char);

/* Android. KeyCharacterMap.get(keycode, 0) supplies the active layout's
 * unmodified character. Num Lock selects keypad digits or navigation. */
[[nodiscard]] int portico_window_key_from_android(uint32_t keycode, uint32_t unmodified_char,
                                                  bool num_lock);

/* Physical scancodes (ADR-0005), layout-independent across every backend. */
[[nodiscard]] portico_window_scancode portico_window_scancode_from_evdev(uint32_t code);
[[nodiscard]] portico_window_scancode portico_window_scancode_from_win32(uint32_t scancode,
                                                                         bool extended);
[[nodiscard]] portico_window_scancode portico_window_scancode_from_mac(uint32_t keycode);
[[nodiscard]] portico_window_scancode portico_window_scancode_from_android(uint32_t keycode);

#endif /* PORTICO_WINDOW_PLATFORM_KEYMAP_H */
