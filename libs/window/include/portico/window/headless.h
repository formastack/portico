/* Deterministic event injection and frame stepping without an OS window. */
#ifndef PORTICO_WINDOW_HEADLESS_H
#define PORTICO_WINDOW_HEADLESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <portico/window/a11y.h>
#include <portico/window/event.h>
#include <portico/window/host.h>
#include <portico/window/loop.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct portico_window_headless portico_window_headless;

/* Sizes are physical pixels. Input is in logical coordinates. All pointers
 * in this report are borrowed only for the duration of the callback. */
typedef struct portico_window_headless_frame {
    uint32_t width, height, clear_color;
    float scale;
    bool full_damage;
    const portico_window_input *input;
} portico_window_headless_frame;
typedef struct portico_window_headless_desc {
    int32_t width, height;
    float scale;
    const portico_window_ui_host *ui;
    portico_window_event_fn on_event;
    void *user;
    bool (*start)(void *user, const portico_window_headless_frame *frame,
                  const portico_window_ui_services *services);
    void (*stop)(void *user);
    bool (*frame)(void *user, const portico_window_headless_frame *frame);
    bool allow_skip; /* Honour per-frame skip hints when input and geometry are unchanged. */
} portico_window_headless_desc;
/* Calls start synchronously. On failure the output is null and stop is
 * omitted. A successful session owns a private event and post queue. */
[[nodiscard]] PORTICO_WINDOW_API bool
portico_window_headless_create(const portico_window_headless_desc *desc,
                               portico_window_headless **out);
PORTICO_WINDOW_API void portico_window_headless_destroy(portico_window_headless *session);

/* Inject one platform-neutral event through the pre-fold event seam (ADR-0107)
 * and fold surviving payloads into the next frame's portico_window_input.
 * Returns true if the event survived `on_event`, false if dropped or invalid. */
PORTICO_WINDOW_API bool portico_window_headless_push_event(portico_window_headless *session,
                                                           const portico_window_event *ev);

/* Drain posted work and fold pending input for one frame. A nonpositive
 * time step selects 1/60 s. Returns false when the frame callback fails. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_headless_step(portico_window_headless *session,
                                                                   float dt_seconds);

/* Query the current physical pixel dimensions of the backing canvas/surface. */
PORTICO_WINDOW_API bool portico_window_headless_pixel_size(const portico_window_headless *session,
                                                           uint32_t *out_width,
                                                           uint32_t *out_height);

/* True once CLOSE was delivered or portico_window_close() / portico_app_quit()
 * was called during a step. */
[[nodiscard]] PORTICO_WINDOW_API bool
portico_window_headless_is_closed(const portico_window_headless *session);

/* Number of frames stepped so far. */
[[nodiscard]] PORTICO_WINDOW_API uint64_t
portico_window_headless_frame_count(const portico_window_headless *session);

/* True when the most recent step produced a presented frame (false when
 * skipped via portico_window_record_mark_static or skip_render). */
[[nodiscard]] PORTICO_WINDOW_API bool
portico_window_headless_last_presented(const portico_window_headless *session);

/* Walk the activated UI snapshot's semantic/accessibility tree. */
PORTICO_WINDOW_API void portico_window_headless_a11y_walk(const portico_window_headless *session,
                                                          portico_window_a11y_visit_fn visit,
                                                          void *visit_user);

/* Activate one semantic node (same verb as assistive technology). */
PORTICO_WINDOW_API void portico_window_headless_a11y_activate(portico_window_headless *session,
                                                              portico_window_node_id id);

/* Move keyboard focus to one semantic node without activating it. */
PORTICO_WINDOW_API void portico_window_headless_a11y_focus(portico_window_headless *session,
                                                           portico_window_node_id id);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_HEADLESS_H */
