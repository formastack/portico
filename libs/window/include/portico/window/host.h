/* Platform input and application callbacks. Logical geometry is in
 * window coordinates. The packed background colour is 0xAARRGGBB. */
#ifndef PORTICO_WINDOW_HOST_H
#define PORTICO_WINDOW_HOST_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <portico/window/a11y.h>
#include <portico/window/a11y_prefs.h>
#include <portico/window/cursor.h>
#include <portico/window/event.h>
#include <portico/window/loop.h>
#include <portico/window/theme.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== */
/*  Folded input                                                       */
/* ================================================================== */

#define PORTICO_WINDOW_INPUT_MAX_KEYS 16
#define PORTICO_WINDOW_TEXT_MAX 256
#define PORTICO_WINDOW_PREEDIT_MAX 256

typedef struct portico_window_key_event {
    int key;      /* PORTICO_WINDOW_KEY_* or unshifted printable ASCII */
    bool pressed; /* down edge if true, up edge if false     */
    bool repeat;  /* synthesised auto-repeat press           */
} portico_window_key_event;

/* Portable key levels from focus snapshots and accepted non-repeat edges.
 * The level persists across frames and clears on focus loss. The history
 * flag applies only to this frame. Custom ids above F12 are edge-only. */
typedef struct portico_window_key_state {
    uint32_t down[PORTICO_WINDOW_KEY_F12 / 32 + 1];
    bool overflowed;
} portico_window_key_state;

typedef enum portico_window_pointer_kind : uint32_t {
    PORTICO_WINDOW_POINTER_MOUSE = 0,
    PORTICO_WINDOW_POINTER_TOUCH = 1,
    PORTICO_WINDOW_POINTER_PEN = 2,
} portico_window_pointer_kind;

/* keys[] is bounded edge history. Use key_state for held keys, including
 * frames where key_state.overflowed is set. on_event sees the full stream. */
typedef struct portico_window_input {
    portico_window_point cursor; /* logical surface-local pixels */
    portico_window_pointer_kind pointer_kind;
    bool mouse_down[PORTICO_WINDOW_BUTTON_COUNT];
    bool mouse_pressed[PORTICO_WINDOW_BUTTON_COUNT];
    bool mouse_released[PORTICO_WINDOW_BUTTON_COUNT];
    float scroll_x, scroll_y;               /* wheel steps (notches)          */
    float scroll_pixels_x, scroll_pixels_y; /* continuous (touchpad) distance */

    uint32_t mods;                           /* PORTICO_WINDOW_MOD_* level state  */
    char text_utf8[PORTICO_WINDOW_TEXT_MAX]; /* committed text this frame */
    portico_window_key_event keys[PORTICO_WINDOW_INPUT_MAX_KEYS];
    uint32_t key_count;

    portico_window_point display_size; /* logical surface extent           */
    float dt_seconds;                  /* simulation step for this frame   */

    char preedit_utf8[PORTICO_WINDOW_PREEDIT_MAX]; /* IME composition in progress */
    uint32_t preedit_cursor;                       /* caret byte offset           */
    uint32_t preedit_sel_lo;                       /* active clause, byte range   */
    uint32_t preedit_sel_hi;
    uint32_t ime_delete_before; /* IME delete_surrounding, bytes */
    uint32_t ime_delete_after;
    /* An asynchronous editor can scope changes to one focused widget.
     * Zero accepts the current focus. Selection offsets apply after commit. */
    uint64_t ime_field_id;
    bool ime_selection;
    uint32_t ime_cursor, ime_anchor; /* UTF-8 byte offsets */

    bool pen_active;    /* tool in proximity and down    */
    float pen_pressure; /* normalised 0..1               */
    bool pen_eraser;
    portico_window_key_state key_state;
} portico_window_input;

[[nodiscard]] static inline bool portico_window_input_key_down(const portico_window_input *in,
                                                               int key) {
    return in && key > 0 && key <= PORTICO_WINDOW_KEY_F12 &&
           (in->key_state.down[key / 32] & (UINT32_C(1) << (key % 32))) != 0;
}

/* ================================================================== */
/*  Frame report                                                       */
/* ================================================================== */

/* The focused text widget, for the platform IME. `utf8 == nullptr` when no
 * text widget is focused or the field is masked. The buffer is borrowed until the next frame. */
typedef struct portico_window_text_context {
    const char *utf8;
    uint32_t len;
    uint32_t cursor; /* caret byte offset in utf8                    */
    bool multiline;
    portico_window_rect caret; /* logical px; w == 0 when there is no caret    */
    uint64_t field_id;         /* zero for a host-managed editor without an id */
    uint32_t selection_anchor; /* byte offset, equals cursor when collapsed */
    bool password;             /* no surrounding text, length or offsets are exposed */
} portico_window_text_context;

/* What the UI layer tells the frame loop after building one frame. */
typedef struct portico_window_ui_frame {
    bool damaged;                 /* visuals differ from the last activated snapshot  */
    bool animating;               /* a time-based value is still in flight            */
    bool caret_ticking;           /* a caret blink clock needs the idle tick          */
    portico_window_cursor cursor; /* semantic cursor under the pointer; DEFAULT = none */
    portico_window_text_context text;
    uint32_t clear_color; /* surface background for this frame             */
} portico_window_ui_frame;

/* ================================================================== */
/*  Platform services offered to the UI layer                          */
/* ================================================================== */

/* Clipboard and drag source, bound to the active window. Paste is
 * asynchronous: `clipboard_request_text` is answered later through
 * `portico_window_ui_host.paste`, never inside the request. */
typedef struct portico_window_ui_services {
    void (*clipboard_set_text)(const char *utf8, size_t len, void *user);
    void (*clipboard_request_text)(void *user);
    int (*start_drag)(const char *text, size_t len, uint32_t actions, void *user);
    void *user;
} portico_window_ui_services;

struct portico_window_ui_host {
    void *user;

    /* Build one frame from `in` and report what the loop needs to know. */
    void (*frame)(void *user, const portico_window_input *in, portico_window_ui_frame *out);

    /* Environment changes, delivered between frames. */
    void (*set_scale)(void *user, float scale);
    void (*set_color_scheme)(void *user, portico_window_color_scheme scheme);
    void (*set_a11y_prefs)(void *user, const portico_window_a11y_prefs *prefs);

    /* Clipboard replies and positioned copies are separate deliveries. */
    void (*paste)(void *user, const char *utf8, size_t len);
    void (*drop)(void *user, const char *utf8, size_t len, portico_window_point pos);

    /* The loop is about to block with nothing pending: trim caches. */
    void (*quiesce)(void *user);

    /* Accessibility: enumerate the semantic tree of the activated snapshot,
     * then act on one node on behalf of an assistive client. Focus and activation
     * are separate verbs on purpose: a screen reader moves focus constantly, and
     * moving it must never press the control it lands on. */
    void (*a11y_walk)(void *user, portico_window_a11y_visit_fn visit, void *visit_user);
    void (*a11y_activate)(void *user, portico_window_node_id id);
    void (*a11y_focus)(void *user, portico_window_node_id id); /* optional */
};

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_HOST_H */
