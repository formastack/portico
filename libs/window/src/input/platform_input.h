/* platform_input.h — platform-neutral input mapping and accumulation.
 *
 * ui's input contract is indexed by PORTICO_WINDOW_BUTTON_LEFT / PORTICO_WINDOW_BUTTON_RIGHT /
 * PORTICO_WINDOW_BUTTON_MIDDLE (see ui/ui.h). Each backend receives native button
 * codes — Linux evdev BTN_* (linux/input-event-codes.h), Win32
 * WM_xBUTTONDOWN / WM_xBUTTONUP messages, Cocoa NSEvent buttonNumber — and
 * must map them onto that contract. This header is the shared mapping
 * layer so no backend ever includes another platform's headers:
 *
 *   1. Translate the native code to portico_window_pointer_button (per-backend switch;
 *      the only place linux/input-event-codes.h, windows.h button codes,
 *      or NSEvent constants may appear).
 *   2. Convert with portico_window_pointer_button_index() to the ui index.
 *
 * Unknown/native-only buttons (X1/X2, buttonNumber ≥ 3, …) translate to
 * PORTICO_WINDOW_POINTER_BUTTON_UNKNOWN and map to -1; backends must ignore those
 * events.
 *
 * It is also the shared home for the scroll-channel classification
 * (below): pure, dependency-free, unit-testable headlessly
 * (libs/window/tests/input/test_platform_input.c).
 */
#ifndef PORTICO_WINDOW_PLATFORM_INPUT_H
#define PORTICO_WINDOW_PLATFORM_INPUT_H

#include <portico/window/host.h>
#include <stdint.h>

typedef struct portico_window_accum {
    double cx, cy; /* latest cursor, surface-local   */
    portico_window_pointer_kind pointer_kind;
    bool down[PORTICO_WINDOW_BUTTON_COUNT];    /* held state (persists)          */
    bool pressed[PORTICO_WINDOW_BUTTON_COUNT]; /* edges this frame               */
    bool released[PORTICO_WINDOW_BUTTON_COUNT];
    double scroll_x, scroll_y;                /* wheel steps (notches) this frame */
    double scroll_px_x, scroll_px_y;          /* continuous (touchpad) distance,
                                                 logical px (see ADR-0036)      */
    uint32_t mods;                            /* level state (persists)         */
    char text[PORTICO_WINDOW_TEXT_MAX];       /* committed text this frame */
    char preedit[PORTICO_WINDOW_PREEDIT_MAX]; /* IME preedit string             */
    uint32_t preedit_cursor;                  /* caret byte offset in preedit   */
    uint32_t preedit_sel_lo;                  /* active clause, byte range      */
    uint32_t preedit_sel_hi;
    bool level_changed; /* modifier or composition updates since the last drain */
    portico_window_key_event keys[PORTICO_WINDOW_INPUT_MAX_KEYS];
    uint32_t key_count;
    portico_window_key_state key_state;
} portico_window_accum;

/* The staging buffers feed portico_window_input by whole-buffer memcpy in
 * portico_window_input_drain; pin the sizes so a ui-side change fails at compile time
 * instead of over-reading the accumulator. */
static_assert(sizeof((portico_window_accum *)nullptr)->text ==
                  sizeof((portico_window_input *)nullptr)->text_utf8,
              "portico_window_accum.text must match portico_window_input.text_utf8");
static_assert(sizeof((portico_window_accum *)nullptr)->preedit ==
                  sizeof((portico_window_input *)nullptr)->preedit_utf8,
              "portico_window_accum.preedit must match portico_window_input.preedit_utf8");

/* Native callbacks deliver events in arrival order. Only values surviving
 * the host callback can enter the accumulator (ADR-0107). */
void portico_window_emit_pointer(portico_window_accum *acc, portico_window_event_type type,
                                 double x, double y);
void portico_window_emit_pointer_with_kind(portico_window_accum *acc,
                                           portico_window_event_type type, double x, double y,
                                           portico_window_pointer_kind kind);
void portico_window_emit_button(portico_window_accum *acc, portico_window_event_button button);
void portico_window_emit_button_with_kind(portico_window_accum *acc,
                                          portico_window_event_button button,
                                          portico_window_pointer_kind kind);
void portico_window_emit_scroll(portico_window_accum *acc, double dx, double dy, bool continuous);
void portico_window_emit_pointer_delta(double dx, double dy);
void portico_window_emit_key(portico_window_accum *acc, int key, bool pressed, bool repeat);
void portico_window_emit_key_physical(portico_window_accum *acc, int key,
                                      portico_window_scancode scancode, bool pressed, bool repeat);
void portico_window_emit_modifiers(portico_window_accum *acc, uint32_t mods);
void portico_window_emit_text_cp(portico_window_accum *acc, uint32_t cp);
void portico_window_emit_text(portico_window_accum *acc, const char *utf8, size_t len);
/* Copy the composition into its fixed frame buffer and clamp all byte
 * offsets to the retained UTF-8 prefix. */
[[nodiscard]] portico_window_event_preedit
portico_window_fold_preedit(char dst[PORTICO_WINDOW_PREEDIT_MAX],
                            portico_window_event_preedit input);
void portico_window_emit_preedit(portico_window_accum *acc, portico_window_event_preedit preedit);

/* Cancel a composition when the native text input session ends. */
static inline void portico_window_clear_preedit(portico_window_accum *acc) {
    acc->level_changed |= acc->preedit[0] != '\0';
    acc->preedit[0] = '\0';
    acc->preedit_cursor = acc->preedit_sel_lo = acc->preedit_sel_hi = 0;
}

/* Motion coalescing distinguishes discrete input from a held button or a
 * change of pointer position. The change check updates the last position. */
[[nodiscard]] bool portico_window_input_discrete(const portico_window_accum *acc);
[[nodiscard]] bool portico_window_input_held(const portico_window_accum *acc);
[[nodiscard]] bool portico_window_input_changed(const portico_window_accum *acc, double *last_x,
                                                double *last_y);
void portico_window_input_drain(portico_window_accum *acc, portico_window_input *in,
                                portico_window_point display_size, float dt);

/* Focus snapshots update levels without replaying shortcut presses. */
static inline void portico_window_set_key_level(portico_window_key_state *state, int key,
                                                bool down) {
    if (key <= 0 || key > PORTICO_WINDOW_KEY_F12)
        return;
    uint32_t *word = &state->down[key / 32];
    uint32_t bit = UINT32_C(1) << (key % 32);
    if (down)
        *word |= bit;
    else
        *word &= ~bit;
}

/* The event callback sees every edge before folding. At capacity keep
 * physical transitions ahead of repeats and releases ahead of presses.
 * Preserve the relative order of all surviving events. */
static inline void portico_window_fold_key(portico_window_key_event *keys, uint32_t *count,
                                           portico_window_key_state *state,
                                           portico_window_event_keyboard edge) {
    if (!edge.repeat)
        portico_window_set_key_level(state, edge.key, edge.pressed);
    if (*count == PORTICO_WINDOW_INPUT_MAX_KEYS) {
        state->overflowed = true;
        if (edge.repeat)
            return;
        uint32_t drop = *count;
        for (uint32_t i = 0; i < *count; ++i) {
            if (keys[i].repeat) {
                drop = i;
                break;
            }
            if (!edge.pressed && keys[i].pressed && (drop == *count || keys[i].key == edge.key))
                drop = i;
        }
        if (drop == *count)
            return;
        for (uint32_t i = drop + 1; i < *count; ++i)
            keys[i - 1] = keys[i];
        --*count;
    }
    keys[(*count)++] =
        (portico_window_key_event){.key = edge.key, .pressed = edge.pressed, .repeat = edge.repeat};
}

static inline void portico_window_clear_held_keys(portico_window_key_state *state, uint32_t *mods) {
    *state = (portico_window_key_state){.overflowed = state->overflowed};
    *mods = 0;
}

typedef enum portico_window_pointer_button : int32_t {
    PORTICO_WINDOW_POINTER_BUTTON_UNKNOWN = -1,
    PORTICO_WINDOW_POINTER_BUTTON_LEFT = 0,
    PORTICO_WINDOW_POINTER_BUTTON_RIGHT,
    PORTICO_WINDOW_POINTER_BUTTON_MIDDLE,
    PORTICO_WINDOW_POINTER_BUTTON_BACK,
    PORTICO_WINDOW_POINTER_BUTTON_FORWARD,
} portico_window_pointer_button;

/* portico_window_input mouse index for `button`, or -1 when the button has no ui
 * slot (caller must drop the event). */
static inline int portico_window_pointer_button_index(portico_window_pointer_button button) {
    switch (button) {
    case PORTICO_WINDOW_POINTER_BUTTON_LEFT:
        return PORTICO_WINDOW_BUTTON_LEFT;
    case PORTICO_WINDOW_POINTER_BUTTON_RIGHT:
        return PORTICO_WINDOW_BUTTON_RIGHT;
    case PORTICO_WINDOW_POINTER_BUTTON_MIDDLE:
        return PORTICO_WINDOW_BUTTON_MIDDLE;
    case PORTICO_WINDOW_POINTER_BUTTON_BACK:
        return PORTICO_WINDOW_BUTTON_BACK;
    case PORTICO_WINDOW_POINTER_BUTTON_FORWARD:
        return PORTICO_WINDOW_BUTTON_FORWARD;
    case PORTICO_WINDOW_POINTER_BUTTON_UNKNOWN:
    default:
        return -1;
    }
}

/* ------------------------------------------------------------------ */
/*  Scroll-channel classification                                      */
/* ------------------------------------------------------------------ */

/* A wheel notch, expressed on the continuous (scroll_pixels_*) channel,
 * matching the ui-side consumer convention (slider.c divides
 * scroll_pixels_y by 40; win32 routes sub-notch deltas at 40 px/notch).
 * Consumers that fold both channels into one distance can multiply wheel
 * steps by this constant. */
#define PORTICO_WINDOW_SCROLL_PIXELS_PER_NOTCH 40.0

/* wl_pointer v5 pairs each optional axis_discrete with the next axis
 * event of that orientation. The two orientations may interleave. */
typedef struct wp_scroll_frame {
    uint32_t source;
    int32_t steps[2];
    bool has_steps[2];
} wp_scroll_frame;

static inline void wp_scroll_discrete(wp_scroll_frame *frame, uint32_t axis, int32_t steps) {
    if (axis < 2) {
        frame->steps[axis] = steps;
        frame->has_steps[axis] = true;
    }
}

static inline double wp_scroll_take(wp_scroll_frame *frame, uint32_t axis, double distance,
                                    bool continuous) {
    if (axis >= 2)
        return 0.0;
    bool discrete = frame->has_steps[axis];
    frame->has_steps[axis] = false;
    if (continuous)
        return distance;
    /* Without explicit steps, wheels typically send 10 units per notch. */
    return discrete ? frame->steps[axis] : distance / 10.0;
}

static inline bool portico_window_scroll_source_is_continuous(uint32_t source) {
    /* Mirrors the WL_POINTER_AXIS_SOURCE_* enum: 0 wheel, 1 finger, 2
     * continuous, 3 wheel tilt. Numeric on purpose — this header must
     * stay compilable where wayland-client headers are unavailable
     * (win32/cocoa backends, headless tests). */
    return source == 1     /* WL_POINTER_AXIS_SOURCE_FINGER      */
           || source == 2; /* WL_POINTER_AXIS_SOURCE_CONTINUOUS */
}

/* ------------------------------------------------------------------ */
/*  Scroll sign convention                                             */
/* ------------------------------------------------------------------ */

/* Invert Wayland's positive-down delta once before the host event seam.
 * Win32 vertical and Cocoa already use the UI sign convention. */
static inline double portico_window_scroll_delta(double platform_delta) {
    return -platform_delta;
}

/* Apply an already-ui-space scroll delta to the accumulator channels
 * (axis 0 = vertical, 1 = horizontal). */
static inline void portico_window_scroll_accum_delta(double *steps_y, double *pixels_y,
                                                     double *steps_x, double *pixels_x,
                                                     uint32_t axis, double delta, bool continuous) {
    if (axis == 0) { /* WL_POINTER_AXIS_VERTICAL_SCROLL */
        if (continuous)
            *pixels_y += delta;
        else
            *steps_y += delta;
    } else { /* WL_POINTER_AXIS_HORIZONTAL_SCROLL */
        if (continuous)
            *pixels_x += delta;
        else
            *steps_x += delta;
    }
}

#endif /* PORTICO_WINDOW_PLATFORM_INPUT_H */
