/*
 * render/headless.h — portable, deterministic headless window session.
 *
 * Drives the exact same portico_render_host, pre-fold event seam (ADR-0107),
 * host display-list recording (ADR-0127), damage ledger (ADR-0205), and
 * presentation pipeline as a native backend, without requiring a display
 * server, compositor, or OS window.
 *
 * Compiles identically on Linux, macOS, Windows, and backend-less builds.
 * Supports two rendering modes:
 *   - CPU canvas (gpu = false, default): no GPU device required, deterministic
 *     in-memory RGBA8 pixel readback.
 *   - GPU offscreen surface (gpu = true): native headless device and
 *     offscreen surface with damage-tracked frames and RGBA8 readback.
 */
#ifndef PORTICO_RENDER_HEADLESS_H
#define PORTICO_RENDER_HEADLESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <portico/render.h>
#include <portico/window/a11y.h>
#include <portico/window/event.h>
#include <portico/window/host.h>
#include <portico/window/loop.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct portico_render_headless portico_render_headless;

typedef struct portico_render_headless_desc {
    int32_t width;                     /* initial logical width (0 = 800)                */
    int32_t height;                    /* initial logical height (0 = 600)               */
    float scale;                       /* device-pixel ratio (<= 0 = 1.0)                */
    bool dark;                         /* initial colour scheme                          */
    bool gpu;                          /* false = CPU canvas; true = Vulkan offscreen    */
    bool no_clear;                     /* skip canvas clear (preserves prepare pass)     */
    const portico_render_host *ui;     /* optional UI layer (window/host.h)              */
    portico_window_event_fn on_event;  /* optional pre-fold event seam (ADR-0107)        */
    portico_render_start_fn start;     /* optional resource setup before first frame     */
    portico_render_stop_fn stop;       /* optional resource teardown before GPU teardown */
    portico_render_record_fn record;   /* optional host canvas recorder                  */
    portico_render_prepare_fn prepare; /* optional pre-canvas GPU pass (gpu = true)     */
    void *user;                        /* opaque pointer forwarded to callbacks          */
} portico_render_headless_desc;

/* Create and start a headless window session.
 * Runs ui->start (if any) and desc->start (if any) before returning.
 * Returns OPTICS_GFX_OK on success. */
[[nodiscard]] PORTICO_RENDER_API optics_gfx_result portico_render_headless_create(
    const portico_render_headless_desc *desc, portico_render_headless **out);

/* Stop and destroy a headless window session in strict dependency order
 * (desc->stop -> ui->stop -> GPU idle -> ui->destroy -> gfx teardown).
 * Safe to call with nullptr. */
PORTICO_RENDER_API void portico_render_headless_destroy(portico_render_headless *session);

/* Inject one platform-neutral event through the pre-fold event seam (ADR-0107)
 * and fold surviving payloads into the next frame's portico_window_input.
 * Returns true if the event survived `on_event`, false if dropped or invalid. */
PORTICO_RENDER_API bool portico_render_headless_push_event(portico_render_headless *session,
                                                           const portico_window_event *ev);

/* Advance the session by one deterministic frame of `dt_seconds` (<= 0 uses
 * 1/60 s): folds queued input, builds the UI frame, records host content,
 * submits onto the CPU or Vulkan offscreen canvas, and activates the snapshot.
 * Returns OPTICS_GFX_OK on success. */
[[nodiscard]] PORTICO_RENDER_API optics_gfx_result
portico_render_headless_step(portico_render_headless *session, float dt_seconds);

/* Query the current physical pixel dimensions of the backing canvas/surface. */
PORTICO_RENDER_API bool portico_render_headless_pixel_size(const portico_render_headless *session,
                                                           uint32_t *out_width,
                                                           uint32_t *out_height);

/* Copy the most recently presented frame as tightly-packed RGBA8 bytes
 * (width * height * 4 bytes) into `out_rgba`. Returns INVALID_STATE before
 * the first presentation or after a failed step. A skipped step preserves
 * the previous successful frame. */
[[nodiscard]] PORTICO_RENDER_API optics_gfx_result portico_render_headless_read_pixels(
    const portico_render_headless *session, uint8_t *out_rgba, size_t byte_cap);

/* True once CLOSE was delivered or portico_window_close() / portico_app_quit()
 * was called during a step. */
[[nodiscard]] PORTICO_RENDER_API bool
portico_render_headless_is_closed(const portico_render_headless *session);

/* Number of frames stepped so far. */
[[nodiscard]] PORTICO_RENDER_API uint64_t
portico_render_headless_frame_count(const portico_render_headless *session);

/* True when the most recent step produced a presented frame (false when
 * skipped via portico_window_record_mark_static or skip_render). */
[[nodiscard]] PORTICO_RENDER_API bool
portico_render_headless_last_presented(const portico_render_headless *session);

/* Walk the activated UI snapshot's semantic/accessibility tree. */
PORTICO_RENDER_API void portico_render_headless_a11y_walk(const portico_render_headless *session,
                                                          portico_window_a11y_visit_fn visit,
                                                          void *visit_user);

/* Activate one semantic node (same verb as assistive technology). */
PORTICO_RENDER_API void portico_render_headless_a11y_activate(portico_render_headless *session,
                                                              portico_window_node_id id);

/* Move keyboard focus to one semantic node without activating it. */
PORTICO_RENDER_API void portico_render_headless_a11y_focus(portico_render_headless *session,
                                                           portico_window_node_id id);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_RENDER_HEADLESS_H */
