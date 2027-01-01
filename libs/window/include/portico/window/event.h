/*
 * window/event.h — the reified, platform-neutral input event (ADR-0107).
 *
 * window owns the platform event loop and is the sole event pump of the
 * stack (ADR-0043, ADR-0084). Native events — Wayland wl_pointer /
 * wl_keyboard / text-input-v3, Win32 WM_*, Cocoa NSEvent — are reified
 * into one `portico_window_event` per native event, in arrival order. The host may
 * observe, drop, or rewrite each event at the single pre-fold seam
 * (`portico_window_event_fn` below) before window folds the survivors into the
 * frame's `portico_window_input` (window/host.h).
 *
 * The pipeline is deliberately one-directional:
 *
 *     native → [reify] → portico_window_event → [intercept: on_event] → [accumulate]
 *            → [fold into portico_window_input] → portico_window_ui_host.frame(in)
 *
 * Rules this type upholds (ADR-0107):
 *   - Platform-neutral. No native handles, pointers, or compositor
 *     serials. Platform-specific capability travels through the capability
 *     APIs (window/capability.h, ADR-0099), never through this struct.
 *   - One vocabulary. Key ids, modifier masks and pointer buttons are the
 *     PORTICO_WINDOW_KEY_* / PORTICO_WINDOW_MOD_* / PORTICO_WINDOW_BUTTON_* values defined below;
 * events and the folded portico_window_input share them.
 *   - Intrinsically ordered. `sequence` is a monotonic counter window stamps
 *     at emit time; it never wraps within an app run.
 *
 * Lifetime: a `portico_window_event` and any string it points at are valid only for
 * the duration of one `on_event` callback. Hosts that need to retain data
 * must copy it. Pointers are nullptr / zero for event kinds without that
 * payload.
 */
#ifndef PORTICO_WINDOW_EVENT_H
#define PORTICO_WINDOW_EVENT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== */
/*  Input vocabulary                                                   */
/* ================================================================== */

typedef enum portico_window_button : uint32_t {
    PORTICO_WINDOW_BUTTON_LEFT = 0,
    PORTICO_WINDOW_BUTTON_RIGHT = 1,
    PORTICO_WINDOW_BUTTON_MIDDLE = 2,
    PORTICO_WINDOW_BUTTON_BACK = 3,
    PORTICO_WINDOW_BUTTON_FORWARD = 4,
} portico_window_button;
#define PORTICO_WINDOW_BUTTON_COUNT 5

/* Layout-independent physical key positions (ADR-0005). Carried on every
 * PORTICO_WINDOW_EVENT_KEY regardless of active keyboard layout or IME state. */
typedef enum portico_window_scancode : uint32_t {
    PORTICO_WINDOW_SCANCODE_NONE = 0,
    PORTICO_WINDOW_SCANCODE_KEY_A,
    PORTICO_WINDOW_SCANCODE_KEY_B,
    PORTICO_WINDOW_SCANCODE_KEY_C,
    PORTICO_WINDOW_SCANCODE_KEY_D,
    PORTICO_WINDOW_SCANCODE_KEY_E,
    PORTICO_WINDOW_SCANCODE_KEY_F,
    PORTICO_WINDOW_SCANCODE_KEY_G,
    PORTICO_WINDOW_SCANCODE_KEY_H,
    PORTICO_WINDOW_SCANCODE_KEY_I,
    PORTICO_WINDOW_SCANCODE_KEY_J,
    PORTICO_WINDOW_SCANCODE_KEY_K,
    PORTICO_WINDOW_SCANCODE_KEY_L,
    PORTICO_WINDOW_SCANCODE_KEY_M,
    PORTICO_WINDOW_SCANCODE_KEY_N,
    PORTICO_WINDOW_SCANCODE_KEY_O,
    PORTICO_WINDOW_SCANCODE_KEY_P,
    PORTICO_WINDOW_SCANCODE_KEY_Q,
    PORTICO_WINDOW_SCANCODE_KEY_R,
    PORTICO_WINDOW_SCANCODE_KEY_S,
    PORTICO_WINDOW_SCANCODE_KEY_T,
    PORTICO_WINDOW_SCANCODE_KEY_U,
    PORTICO_WINDOW_SCANCODE_KEY_V,
    PORTICO_WINDOW_SCANCODE_KEY_W,
    PORTICO_WINDOW_SCANCODE_KEY_X,
    PORTICO_WINDOW_SCANCODE_KEY_Y,
    PORTICO_WINDOW_SCANCODE_KEY_Z,
    PORTICO_WINDOW_SCANCODE_DIGIT_0,
    PORTICO_WINDOW_SCANCODE_DIGIT_1,
    PORTICO_WINDOW_SCANCODE_DIGIT_2,
    PORTICO_WINDOW_SCANCODE_DIGIT_3,
    PORTICO_WINDOW_SCANCODE_DIGIT_4,
    PORTICO_WINDOW_SCANCODE_DIGIT_5,
    PORTICO_WINDOW_SCANCODE_DIGIT_6,
    PORTICO_WINDOW_SCANCODE_DIGIT_7,
    PORTICO_WINDOW_SCANCODE_DIGIT_8,
    PORTICO_WINDOW_SCANCODE_DIGIT_9,
    PORTICO_WINDOW_SCANCODE_ARROW_UP,
    PORTICO_WINDOW_SCANCODE_ARROW_DOWN,
    PORTICO_WINDOW_SCANCODE_ARROW_LEFT,
    PORTICO_WINDOW_SCANCODE_ARROW_RIGHT,
    PORTICO_WINDOW_SCANCODE_SPACE,
    PORTICO_WINDOW_SCANCODE_ENTER,
    PORTICO_WINDOW_SCANCODE_ESCAPE,
    PORTICO_WINDOW_SCANCODE_TAB,
    PORTICO_WINDOW_SCANCODE_BACKSPACE,
    PORTICO_WINDOW_SCANCODE_DELETE,
    PORTICO_WINDOW_SCANCODE_INSERT,
    PORTICO_WINDOW_SCANCODE_HOME,
    PORTICO_WINDOW_SCANCODE_END,
    PORTICO_WINDOW_SCANCODE_PAGE_UP,
    PORTICO_WINDOW_SCANCODE_PAGE_DOWN,
    PORTICO_WINDOW_SCANCODE_SHIFT_LEFT,
    PORTICO_WINDOW_SCANCODE_SHIFT_RIGHT,
    PORTICO_WINDOW_SCANCODE_CONTROL_LEFT,
    PORTICO_WINDOW_SCANCODE_CONTROL_RIGHT,
    PORTICO_WINDOW_SCANCODE_ALT_LEFT,
    PORTICO_WINDOW_SCANCODE_ALT_RIGHT,
    PORTICO_WINDOW_SCANCODE_META_LEFT,
    PORTICO_WINDOW_SCANCODE_META_RIGHT,
    PORTICO_WINDOW_SCANCODE_MINUS,
    PORTICO_WINDOW_SCANCODE_EQUAL,
    PORTICO_WINDOW_SCANCODE_BRACKET_LEFT,
    PORTICO_WINDOW_SCANCODE_BRACKET_RIGHT,
    PORTICO_WINDOW_SCANCODE_BACKSLASH,
    PORTICO_WINDOW_SCANCODE_SEMICOLON,
    PORTICO_WINDOW_SCANCODE_QUOTE,
    PORTICO_WINDOW_SCANCODE_BACKQUOTE,
    PORTICO_WINDOW_SCANCODE_COMMA,
    PORTICO_WINDOW_SCANCODE_PERIOD,
    PORTICO_WINDOW_SCANCODE_SLASH,
    PORTICO_WINDOW_SCANCODE_F1,
    PORTICO_WINDOW_SCANCODE_F2,
    PORTICO_WINDOW_SCANCODE_F3,
    PORTICO_WINDOW_SCANCODE_F4,
    PORTICO_WINDOW_SCANCODE_F5,
    PORTICO_WINDOW_SCANCODE_F6,
    PORTICO_WINDOW_SCANCODE_F7,
    PORTICO_WINDOW_SCANCODE_F8,
    PORTICO_WINDOW_SCANCODE_F9,
    PORTICO_WINDOW_SCANCODE_F10,
    PORTICO_WINDOW_SCANCODE_F11,
    PORTICO_WINDOW_SCANCODE_F12,
    PORTICO_WINDOW_SCANCODE_NUMPAD_0,
    PORTICO_WINDOW_SCANCODE_NUMPAD_1,
    PORTICO_WINDOW_SCANCODE_NUMPAD_2,
    PORTICO_WINDOW_SCANCODE_NUMPAD_3,
    PORTICO_WINDOW_SCANCODE_NUMPAD_4,
    PORTICO_WINDOW_SCANCODE_NUMPAD_5,
    PORTICO_WINDOW_SCANCODE_NUMPAD_6,
    PORTICO_WINDOW_SCANCODE_NUMPAD_7,
    PORTICO_WINDOW_SCANCODE_NUMPAD_8,
    PORTICO_WINDOW_SCANCODE_NUMPAD_9,
    PORTICO_WINDOW_SCANCODE_NUMPAD_ADD,
    PORTICO_WINDOW_SCANCODE_NUMPAD_SUBTRACT,
    PORTICO_WINDOW_SCANCODE_NUMPAD_MULTIPLY,
    PORTICO_WINDOW_SCANCODE_NUMPAD_DIVIDE,
    PORTICO_WINDOW_SCANCODE_NUMPAD_DECIMAL,
    PORTICO_WINDOW_SCANCODE_NUMPAD_ENTER,
    PORTICO_WINDOW_SCANCODE_COUNT,
} portico_window_scancode;

/* Key ids, identical on every backend (ADR-0202). The values below name the
 * non-printing keys. Every other key's id is the character it produces with no
 * modifiers in the active layout when that is printable ASCII (0x20-0x7E),
 * letters lowercased ('a', never 'A'; '1', never '!'). Keypad keys report the
 * key they act as: Enter is RETURN, digits and operators are their ASCII, and
 * with Num Lock off the navigation keys are the navigation ids. A key with no
 * id (Page Up, Insert, a dead key, a non-ASCII character) produces no key
 * event; its text still arrives as committed text. */
#define PORTICO_WINDOW_KEY_ESCAPE 256
#define PORTICO_WINDOW_KEY_TAB 258
#define PORTICO_WINDOW_KEY_RETURN 259
#define PORTICO_WINDOW_KEY_BACKSPACE 260
#define PORTICO_WINDOW_KEY_DELETE 261
#define PORTICO_WINDOW_KEY_LEFT 262
#define PORTICO_WINDOW_KEY_RIGHT 263
#define PORTICO_WINDOW_KEY_HOME 264
#define PORTICO_WINDOW_KEY_END 265
#define PORTICO_WINDOW_KEY_UP 266
#define PORTICO_WINDOW_KEY_DOWN 267
#define PORTICO_WINDOW_KEY_F1 280
#define PORTICO_WINDOW_KEY_F2 281
#define PORTICO_WINDOW_KEY_F3 282
#define PORTICO_WINDOW_KEY_F4 283
#define PORTICO_WINDOW_KEY_F5 284
#define PORTICO_WINDOW_KEY_F6 285
#define PORTICO_WINDOW_KEY_F7 286
#define PORTICO_WINDOW_KEY_F8 287
#define PORTICO_WINDOW_KEY_F9 288
#define PORTICO_WINDOW_KEY_F10 289
#define PORTICO_WINDOW_KEY_F11 290
#define PORTICO_WINDOW_KEY_F12 291

/* Modifier level-state bits. */
#define PORTICO_WINDOW_MOD_SHIFT (1u << 0)
#define PORTICO_WINDOW_MOD_CTRL (1u << 1)
#define PORTICO_WINDOW_MOD_ALT (1u << 2)
#define PORTICO_WINDOW_MOD_SUPER (1u << 3)

/* ================================================================== */
/*  Event kind                                                         */
/* ================================================================== */

/* Fixed underlying type (C23): the wire identity of an event is a
 * uint32_t, stable across the stack and across platforms. */
typedef enum portico_window_event_type : uint32_t {
    PORTICO_WINDOW_EVENT_NONE = 0,

    PORTICO_WINDOW_EVENT_POINTER_ENTER,  /* payload: pointer                       */
    PORTICO_WINDOW_EVENT_POINTER_LEAVE,  /* payload: pointer (off-screen sentinel) */
    PORTICO_WINDOW_EVENT_POINTER_MOVE,   /* payload: pointer                       */
    PORTICO_WINDOW_EVENT_POINTER_BUTTON, /* payload: button                        */
    PORTICO_WINDOW_EVENT_SCROLL,         /* payload: scroll                        */

    PORTICO_WINDOW_EVENT_KEY,         /* payload: keyboard                      */
    PORTICO_WINDOW_EVENT_MODIFIERS,   /* payload: modifiers (level state)       */
    PORTICO_WINDOW_EVENT_TEXT_COMMIT, /* payload: text (IME / layout commit)    */
    PORTICO_WINDOW_EVENT_PREEDIT,     /* payload: preedit                       */
    PORTICO_WINDOW_EVENT_IME_DELETE,  /* payload: ime_delete (delete_surrounding)*/

    PORTICO_WINDOW_EVENT_TABLET, /* payload: tablet (pen: pressure, tilt)  */
    PORTICO_WINDOW_EVENT_DND,    /* payload: dnd (drag-and-drop)           */

    PORTICO_WINDOW_EVENT_RESIZE, /* payload: resize                        */
    PORTICO_WINDOW_EVENT_SCALE,  /* payload: scale                         */
    PORTICO_WINDOW_EVENT_FOCUS,  /* payload: focus                         */
    PORTICO_WINDOW_EVENT_CLOSE,  /* payload: none                          */
    PORTICO_WINDOW_EVENT_TOUCH,  /* payload: touch                         */
    /* No payload. Desktop loops resume once and pause on shutdown. Android
     * can resume or pause repeatedly, independently of surface lifetime. */
    PORTICO_WINDOW_EVENT_RESUMED,
    PORTICO_WINDOW_EVENT_PAUSED,
    PORTICO_WINDOW_EVENT_POINTER_DELTA, /* payload: pointer_delta (locked relative motion) */
} portico_window_event_type;

/* Event flags, OR'd into portico_window_event.flags. */
typedef enum portico_window_event_flag : uint32_t {
    PORTICO_WINDOW_EVENT_F_NONE = 0,
    /* Lifecycle-critical: window must observe it to keep window state
     * coherent. The host may read it but cannot drop it; window ignores a
     * DROP disposition for flagged events (ADR-0107). */
    PORTICO_WINDOW_EVENT_F_UNDROPPABLE = 1u << 0,
} portico_window_event_flag;

/* ================================================================== */
/*  Event payloads & tagged event                                     */
/* ================================================================== */

typedef struct portico_window_event_pointer {
    float x, y; /* logical surface-local pixels */
} portico_window_event_pointer;

typedef struct portico_window_event_pointer_delta {
    float dx, dy; /* unaccelerated relative motion while pointer lock is active */
} portico_window_event_pointer_delta;

typedef enum portico_window_touch_phase : uint32_t {
    PORTICO_WINDOW_TOUCH_DOWN,
    PORTICO_WINDOW_TOUCH_MOVE,
    PORTICO_WINDOW_TOUCH_UP,
    PORTICO_WINDOW_TOUCH_CANCEL,
} portico_window_touch_phase;

/* One contact, in upright logical surface coordinates. An id remains stable
 * until UP or CANCEL and can then be reused. Android emits the first finger
 * as primary. Its surviving events also produce a pointer move or left-button
 * edge for widgets. Drop the primary DOWN to handle a gesture exclusively.
 * Contact identity and phase are observations. Position edits carry through
 * to pointer emulation. A cancelled contact releases outside the window. */
typedef struct portico_window_event_touch {
    uint32_t id;
    portico_window_touch_phase phase;
    float x, y;
    float pressure;
    bool primary;
} portico_window_event_touch;

typedef struct portico_window_event_button {
    float x, y;   /* logical surface-local pixels     */
    int button;   /* PORTICO_WINDOW_BUTTON_*           */
    bool pressed; /* true = down edge, false = up edge */
} portico_window_event_button;

typedef struct portico_window_event_scroll {
    float dx, dy;    /* delta; units per `continuous` */
    bool continuous; /* true = logical px (touchpad)  */
                     /* false = wheel notches         */
} portico_window_event_scroll;

typedef struct portico_window_event_keyboard {
    int key;                          /* PORTICO_WINDOW_KEY_* or printable ASCII, or 0 */
    portico_window_scancode scancode; /* physical key position (ADR-0005)             */
    bool pressed;                     /* down edge / up edge                          */
    bool repeat;                      /* synthesised auto-repeat press                */
    uint32_t mods;                    /* PORTICO_WINDOW_MOD_* level state at the edge */
} portico_window_event_keyboard;

typedef struct portico_window_event_modifiers {
    uint32_t mods; /* PORTICO_WINDOW_MOD_* level state */
} portico_window_event_modifiers;

typedef struct portico_window_event_text {
    const char *utf8; /* committed UTF-8, NUL-terminated */
    size_t len;       /* byte length, excluding NUL      */
} portico_window_event_text;

typedef struct portico_window_event_preedit {
    const char *utf8; /* preedit UTF-8, NUL-terminated */
    size_t len;       /* byte length, excluding NUL    */
    uint32_t cursor;  /* caret byte offset in utf8     */
    uint32_t sel_lo;  /* active clause byte range      */
    uint32_t sel_hi;
} portico_window_event_preedit;

typedef struct portico_window_event_ime_delete {
    uint32_t before; /* bytes to delete before the caret */
    uint32_t after;  /* bytes to delete after the caret  */
} portico_window_event_ime_delete;

typedef struct portico_window_event_tablet {
    float x, y;           /* logical surface-local pixels         */
    float pressure;       /* normalised 0..1                      */
    float tilt_x, tilt_y; /* normalised -1..1                     */
    bool eraser;          /* eraser end of the tool               */
    bool barrel;          /* barrel button pressed                */
    bool proximity;       /* tool in range (not necessarily down) */
} portico_window_event_tablet;

typedef struct portico_window_event_dnd {
    float x, y;       /* logical surface-local pixels        */
    const char *text; /* dropped text, or nullptr               */
    size_t len;
    const char *mime; /* offered MIME type, or nullptr          */
    bool active;      /* enter/motion = true, leave = false  */
} portico_window_event_dnd;

typedef struct portico_window_event_resize {
    uint32_t width, height; /* logical surface size */
} portico_window_event_resize;

typedef struct portico_window_event_scale {
    float scale; /* device-pixel ratio */
} portico_window_event_scale;

typedef struct portico_window_event_focus {
    bool focused; /* true = gained focus, false = lost */
} portico_window_event_focus;

typedef struct portico_window_event {
    portico_window_event_type type; /* which union member is live           */
    uint32_t flags;                 /* portico_window_event_flag bits        */
    uint64_t sequence;              /* monotonic, stamped by window on emit */

    union {
        portico_window_event_pointer pointer;
        portico_window_event_pointer_delta pointer_delta;
        portico_window_event_touch touch;
        portico_window_event_button button;
        portico_window_event_scroll scroll;
        portico_window_event_keyboard keyboard;
        portico_window_event_modifiers modifiers;
        portico_window_event_text text;
        portico_window_event_preedit preedit;
        portico_window_event_ime_delete ime_delete;
        portico_window_event_tablet tablet;
        portico_window_event_dnd dnd;
        portico_window_event_resize resize;
        portico_window_event_scale scale;
        portico_window_event_focus focus;

        /* PORTICO_WINDOW_EVENT_NONE / PORTICO_WINDOW_EVENT_POINTER_LEAVE /
         * PORTICO_WINDOW_EVENT_CLOSE carry no payload. */
    };
} portico_window_event;

/* ================================================================== */
/*  Host interception seam                                             */
/* ================================================================== */

/* The host's answer to one intercepted event. */
typedef enum portico_window_event_disposition : uint32_t {
    PORTICO_WINDOW_EVENT_PASS = 0, /* deliver the (possibly rewritten) event   */
    PORTICO_WINDOW_EVENT_DROP = 1, /* discard it; it never reaches the snapshot */
} portico_window_event_disposition;

/* Host interception callback (portico_window_opts.on_event, ADR-0107).
 *
 * Invoked once per reified event, in arrival order, synchronously on the
 * portico_window_run thread, before folding and outside the UI layer's frame.
 * The host may mutate `*ev` fields and return PASS to deliver the
 * rewritten event, or return DROP to discard it. For events flagged
 * PORTICO_WINDOW_EVENT_F_UNDROPPABLE the host is still called but window ignores a
 * DROP. CLOSE, RESIZE, SCALE, FOCUS, RESUMED and PAUSED are observe-only.
 * Edits to those events are ignored. `user` is the pointer passed in
 * portico_window_opts.
 *
 * The callback must not re-enter portico_window_run. */
typedef portico_window_event_disposition (*portico_window_event_fn)(portico_window_event *ev,
                                                                    void *user);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_EVENT_H */
