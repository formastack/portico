/* event.c — the shared pre-fold event seam (ADR-0107).
 *
 * State is main-thread-only by construction: portico_window_run blocks the
 * calling thread and owns the only seam. See event_internal.h for the
 * contract and the pipeline the backends follow.
 */

#include "input/event_internal.h"

#include <stddef.h>

static portico_window_event_fn g_seam_fn;
static void *g_seam_user;
static uint64_t g_sequence;

void portico_window__event_seam_configure(portico_window_event_fn fn, void *user) {
    g_seam_fn = fn;
    g_seam_user = user;
    g_sequence = 0;
}

void portico_window__event_seam_clear(void) {
    g_seam_fn = nullptr;
    g_seam_user = nullptr;
}

[[nodiscard]] bool portico_window__event_seam_emit_with(portico_window_event_fn fn, void *user,
                                                        uint64_t *sequence,
                                                        portico_window_event *ev) {
    if (sequence)
        ev->sequence = ++(*sequence);

    /* No seam: deliver unconditionally at zero cost. */
    if (fn == nullptr)
        return true;

    /* Native and injected lifecycle events have identical delivery rules. */
    if (ev->type == PORTICO_WINDOW_EVENT_CLOSE || ev->type == PORTICO_WINDOW_EVENT_RESIZE ||
        ev->type == PORTICO_WINDOW_EVENT_SCALE || ev->type == PORTICO_WINDOW_EVENT_FOCUS ||
        ev->type == PORTICO_WINDOW_EVENT_RESUMED || ev->type == PORTICO_WINDOW_EVENT_PAUSED) {
        ev->flags |= PORTICO_WINDOW_EVENT_F_UNDROPPABLE;
        /* Lifecycle changes are observe-only. Injected events still have to
         * fold the original type and payload after the callback returns. */
        portico_window_event observed = *ev;
        (void)fn(&observed, user);
        return true;
    }

    /* Snapshot the undroppable flag before the callback: a host that
     * clears it mid-call cannot thereby make a lifecycle event droppable. */
    bool undroppable = (ev->flags & PORTICO_WINDOW_EVENT_F_UNDROPPABLE) != 0;

    portico_window_event_disposition disposition = fn(ev, user);

    if (undroppable)
        return true;
    return disposition == PORTICO_WINDOW_EVENT_PASS;
}

[[nodiscard]] bool portico_window__event_seam_emit(portico_window_event *ev) {
    return portico_window__event_seam_emit_with(g_seam_fn, g_seam_user, &g_sequence, ev);
}

/* Lifecycle events are observe-only (undroppable): window already applied
 * the platform state; the host may read them but the payload is not folded
 * back. */
void portico_window_emit_resize(uint32_t w, uint32_t h) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_RESIZE,
                               .resize = {.width = w, .height = h}};
    (void)portico_window__event_seam_emit(&ev);
}
void portico_window_emit_scale(float scale) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_SCALE, .scale = {.scale = scale}};
    (void)portico_window__event_seam_emit(&ev);
}
void portico_window_emit_focus(bool focused) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_FOCUS, .focus = {.focused = focused}};
    (void)portico_window__event_seam_emit(&ev);
}
void portico_window_emit_close(void) {
    portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_CLOSE);
}
void portico_window_emit_lifecycle(portico_window_event_type type) {
    portico_window_event ev = {.type = type};
    (void)portico_window__event_seam_emit(&ev);
}
