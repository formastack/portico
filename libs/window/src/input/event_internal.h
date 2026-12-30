/* event_internal.h — the shared pre-fold event seam (ADR-0107).
 *
 * This is the single interception point between window's reification of a
 * native event and the folding of surviving events into the frame's
 * portico_window_input. Every backend routes each reified `portico_window_event` through
 * portico_window__event_seam_emit() before applying it to its accumulator:
 *
 *     portico_window_event ev = { .type = ..., .flags = ..., .<payload> = ... };
 *     if (!portico_window__event_seam_emit(&ev))
 *         return;                 // host dropped it
 *     apply(ev);                  // possibly host-rewritten fields
 *
 * portico_window__event_seam_emit() stamps the monotonic sequence, runs the host
 * callback (if any), and enforces the undroppable rule. The seam state is
 * configured once by portico_window_run() (src/app.c) from cfg->on_event /
 * cfg->user and cleared on return.
 *
 * Thread-affinity (ADR-0043): exactly one app runs per process, on the
 * thread executing portico_window_run. The seam is intentionally not atomic —
 * it is main-thread state, like every other window callback.
 */
#ifndef PORTICO_WINDOW_EVENT_INTERNAL_H
#define PORTICO_WINDOW_EVENT_INTERNAL_H

#include <portico/window/event.h>

/* Install the active host seam and reset the sequence counter. `fn` may
 * be NULL (no interception). Called at the top of portico_window_run. */
void portico_window__event_seam_configure(portico_window_event_fn fn, void *user);

/* Release the seam after the backend returns. */
void portico_window__event_seam_clear(void);

/* Run the seam over one event using caller-owned seam state (used by
 * per-session headless hosts so multiple concurrent sessions never clobber
 * each other's callback or sequence counter). */
[[nodiscard]] bool portico_window__event_seam_emit_with(portico_window_event_fn fn, void *user,
                                                        uint64_t *sequence,
                                                        portico_window_event *ev);

/* Run the seam over one event.
 *
 * Stamps ev->sequence, then (when a callback is installed) invokes it in
 * arrival order. Returns true when the event should be delivered to the
 * accumulator and false when the host dropped it. Events flagged
 * PORTICO_WINDOW_EVENT_F_UNDROPPABLE are always delivered, even if the callback
 * returns PORTICO_WINDOW_EVENT_DROP; the flag is snapshotted before the callback so
 * a host cannot clear it mid-call. */
[[nodiscard]] bool portico_window__event_seam_emit(portico_window_event *ev);

/* Lifecycle changes are already applied before hosts observe them. */
void portico_window_emit_resize(uint32_t w, uint32_t h);
void portico_window_emit_scale(float scale);
void portico_window_emit_focus(bool focused);
void portico_window_emit_close(void);
void portico_window_emit_lifecycle(portico_window_event_type type);

#endif /* PORTICO_WINDOW_EVENT_INTERNAL_H */
