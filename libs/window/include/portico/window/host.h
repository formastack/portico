/*
 * window/host.h — the UI-host seam: how a UI layer plugs into the window frame loop.
 *
 * window owns the window, the event pump, the gfx device/surface/canvas and the
 * frame cadence. It does not know what draws the UI. A UI layer (ui through
 * `app`, or anything else) implements `portico_window_ui_host` and hands it to
 * portico_window_run via `portico_window_opts.ui`; window calls it at fixed points of the
 * frame and never includes a UI header.
 *
 * Per frame, on the portico_window_run thread:
 *
 *     native events → portico_window_event → on_event → fold → portico_window_input
 *       → ui.frame(in, &report)          build + layout + interaction
 *       → pacer decides paint / skip / quiesce from `report`
 *       → ui.snapshot_create             immutable visuals for this build
 *       → ui.snapshot_submit(canvas)     may run on the presentation thread
 *       → ui.snapshot_activate           the frame reached the display
 *
 * Threading: every callback runs on the portico_window_run thread except
 * `snapshot_submit`, `snapshot_retain` and `snapshot_release`, which may run on
 * the presentation thread (ADR-0124) and must only touch the snapshot.
 *
 * Every function pointer is optional; a null entry is a no-op with a neutral
 * result. `portico_window_opts.ui == nullptr` is a window with host canvas content
 * only.
 */
#ifndef PORTICO_WINDOW_HOST_H
#define PORTICO_WINDOW_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <optics/gfx/canvas.h>
#include <optics/gfx/core.h>
#include <optics/gfx/math.h>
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
    optics_gfx_point cursor; /* logical surface-local pixels */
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

    optics_gfx_point display_size; /* logical surface extent           */
    float dt_seconds;              /* simulation step for this frame   */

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
    optics_gfx_rect caret;     /* logical px; w == 0 when there is no caret    */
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
    optics_gfx_color clear_color; /* surface background for this frame             */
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

typedef struct portico_window_ui_start_info {
    optics_gfx_device *device; /* borrowed for the whole run                 */
    float scale;               /* device-pixel ratio at startup              */
    bool dark;                 /* resolved colour scheme (forced or system)  */
    portico_window_ui_services services;
} portico_window_ui_start_info;

/* ================================================================== */
/*  The UI host                                                        */
/* ================================================================== */

/* Immutable visuals of one built frame; owned and defined by the UI layer. */
typedef struct portico_window_ui_snapshot portico_window_ui_snapshot;

#define PORTICO_WINDOW_DAMAGE_RECTS_CAPACITY 64

struct portico_window_ui_host {
    void *user;

    /* Lifecycle. `start` runs once the device, surface and canvas exist and
     * before the first frame; false aborts the run. `stop` runs after the
     * frame loop while every window object is still alive. `destroy` runs after
     * the device has gone idle and must release everything the UI layer owns. */
    bool (*start)(void *user, const portico_window_ui_start_info *info);
    void (*stop)(void *user);
    void (*destroy)(void *user);

    /* Build one frame from `in` and report what the loop needs to know. */
    void (*frame)(void *user, const portico_window_input *in, portico_window_ui_frame *out);

    /* Environment changes, delivered between frames. */
    void (*set_scale)(void *user, float scale);
    void (*set_color_scheme)(void *user, portico_window_color_scheme scheme);
    void (*set_a11y_prefs)(void *user, const portico_window_a11y_prefs *prefs);

    /* Asynchronous deliveries. */
    void (*paste)(void *user, const char *utf8, size_t len);
    void (*drop)(void *user, const char *utf8, size_t len, optics_gfx_point pos);

    /* The loop is about to block with nothing pending: trim caches. */
    void (*quiesce)(void *user);

    /* Logical-pixel damage of the frame just built. Returns the number of
     * rectangles written; 0 means "everything". */
    uint32_t (*damage_rects)(void *user, optics_gfx_rect *rects, uint32_t capacity);

    /* Presentation. */
    optics_gfx_result (*snapshot_create)(void *user, portico_window_ui_snapshot **out);
    optics_gfx_result (*snapshot_submit)(const portico_window_ui_snapshot *snapshot,
                                         optics_gfx_canvas *canvas);
    optics_gfx_result (*snapshot_activate)(void *user, portico_window_ui_snapshot *snapshot);
    portico_window_ui_snapshot *(*snapshot_retain)(portico_window_ui_snapshot *snapshot);
    void (*snapshot_release)(portico_window_ui_snapshot *snapshot);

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
