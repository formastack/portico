#ifndef PORTICO_UI_INPUT_INPUT_H
#define PORTICO_UI_INPUT_INPUT_H

#include "../store/node.h"

/* Live cursor selection and snapshot hit testing follow the same paint order.
 * The caller breaks ties by traversal order. */
typedef struct portico_ui_hit_order {
    portico_ui_band band;
    uint32_t index;
    bool split_handle;
} portico_ui_hit_order;

static inline unsigned portico_ui__band_rank(portico_ui_band band) {
    return band == PORTICO_UI_BAND_BACKDROP ? 0 : band == PORTICO_UI_BAND_BASE ? 1 : (unsigned)band;
}

static inline bool portico_ui__hit_above(portico_ui_hit_order a, portico_ui_hit_order b,
                                         bool later) {
    if (a.band != b.band)
        return portico_ui__band_rank(a.band) > portico_ui__band_rank(b.band);
    if (a.index != b.index)
        return a.index > b.index;
    if (a.split_handle != b.split_handle)
        return a.split_handle;
    return later;
}

/* input / interaction (input.c, focus.c) */
portico_ui_response portico_ui__interact(portico_ui *ui, portico_ui_node *n, bool focusable,
                                         bool tab_stop, bool disabled);
void portico_ui__cursor_resolve(portico_ui *ui);
static inline void portico_ui__node_set_cursor(portico_ui_node *n, portico_ui_cursor_hint hint) {
    if (n) {
        n->cursor_hint = hint;
        n->has_cursor_hint = true;
    }
}
void portico_ui__focus_tab(portico_ui *ui);

/* Semantic interaction feedback helpers (input/feedback.c, ADR-0213). */
void portico_ui__feedback_push(portico_ui *ui, portico_ui_feedback_kind kind, portico_ui_id id,
                               portico_ui_role role, uint32_t tag, float value);
void portico_ui__feedback_replace(portico_ui *ui, portico_ui_id id,
                                  portico_ui_feedback_kind from_kind,
                                  portico_ui_feedback_kind to_kind);
void portico_ui__feedback_drop(portico_ui *ui, portico_ui_id id, portico_ui_feedback_kind kind);
void portico_ui__feedback_resolve_roles(portico_ui *ui);

/* clipboard + IME (clipboard.c, ADR-0036) — internal helpers for text
 * widgets (a single-line text input is the intended consumer). */
void portico_ui__set_caret_rect(portico_ui *ui, optics_gfx_rect r);
/* Borrow + clear any pending paste. Returns NULL when none. The buffer
 * is valid for the rest of the frame. */
const char *portico_ui__take_paste(portico_ui *ui, uint32_t *out_len);

/* True when a node emitted ABOVE the widget — a strictly-higher band, or
 * the same band with a strictly greater registration index — covers the
 * cursor: occlusion *is* the reversed global emission order (ADR-0060; the
 * old eclipse mechanism is deleted). Also true for widgets inside a
 * hit-transparent BACKDROP node. Widgets with their own hit-testing (table
 * rows, scrollbars, wheel routing) must check this in addition to
 * portico_ui__interact so placed nodes above them swallow the interaction too. */
bool portico_ui__widget_occluded(const portico_ui *ui, const portico_ui_node *n);
/* Test a supplied position against the presented bounds, clip and occluders. */
bool portico_ui__snapshot_hit(const portico_ui_node *n, optics_gfx_point p);
bool portico_ui__snapshot_point_clipped(const portico_ui_node *n, optics_gfx_point p);
/* True when point `p` falls outside the viewport of any scroll ancestor
 * of `n`. Scroll containers clip their children's RENDERING to the
 * viewport; hit-testing must apply the same clip, otherwise children
 * scrolled out of view stay hoverable/clickable through whatever is
 * painted over them (a queue item folded below the viewport edge
 * reacting under the player bar). ABS ancestors escape ancestor clips
 * (ADR-0060), so the walk stops at the nearest ABS node. Every
 * interactive hit-test must consult this in addition to the widget's
 * own rect. */
bool portico_ui__point_clipped_by_scroll(const portico_ui_node *n, optics_gfx_point p);

#endif
