/*
 * window/headless.h — portable, deterministic headless window session.
 *
 * Drives the exact same portico_window_ui_host, pre-fold event seam (ADR-0107),
 * host display-list recording (ADR-0127), damage ledger (ADR-0205), and
 * presentation pipeline as a native backend, without requiring a display
 * server, compositor, or OS window.
 *
 * Compiles identically on Linux, macOS, Windows, and backend-less builds.
 * Supports two rendering modes:
 *   - CPU canvas (gpu = false, default): zero Vulkan dependency, deterministic
 *     in-memory RGBA8 pixel readback.
 *   - Vulkan offscreen surface (gpu = true): real headless Vulkan device and
 *     offscreen surface with damage-tracked frames and RGBA8 readback.
 */
#ifndef PORTICO_WINDOW_HEADLESS_H
#define PORTICO_WINDOW_HEADLESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <optics/gfx/core.h>
#include <portico/window/a11y.h>
#include <portico/window/event.h>
#include <portico/window/host.h>
#include <portico/window/loop.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct portico_window_headless portico_window_headless;

typedef struct portico_window_headless_desc {
    int32_t width;                     /* initial logical width (0 = 800)                */
    int32_t height;                    /* initial logical height (0 = 600)               */
    float scale;                       /* device-pixel ratio (<= 0 = 1.0)                */
    bool dark;                         /* initial colour scheme                          */
    bool gpu;                          /* false = CPU canvas; true = Vulkan offscreen    */
    bool no_clear;                     /* skip canvas clear (preserves prepare pass)     */
    const portico_window_ui_host *ui;  /* optional UI layer (window/host.h)              */
    portico_window_event_fn on_event;  /* optional pre-fold event seam (ADR-0107)        */
    portico_window_start_fn start;     /* optional resource setup before first frame     */
    portico_window_stop_fn stop;       /* optional resource teardown before GPU teardown */
    portico_window_record_fn record;   /* optional host canvas recorder                  */
    portico_window_prepare_fn prepare; /* optional pre-canvas GPU pass (gpu = true)     */
    void *user;                        /* opaque pointer forwarded to callbacks          */
} portico_window_headless_desc;

/* Create and start a headless window session.
 * Runs ui->start (if any) and desc->start (if any) before returning.
 * Returns OPTICS_GFX_OK on success. */
[[nodiscard]] PORTICO_WINDOW_API optics_gfx_result portico_window_headless_create(
    const portico_window_headless_desc *desc, portico_window_headless **out);

/* Stop and destroy a headless window session in strict dependency order
 * (desc->stop -> ui->stop -> GPU idle -> ui->destroy -> gfx teardown).
 * Safe to call with nullptr. */
PORTICO_WINDOW_API void portico_window_headless_destroy(portico_window_headless *session);

/* Inject one platform-neutral event through the pre-fold event seam (ADR-0107)
 * and fold surviving payloads into the next frame's portico_window_input.
 * Returns true if the event survived `on_event`, false if dropped or invalid. */
PORTICO_WINDOW_API bool portico_window_headless_push_event(portico_window_headless *session,
                                                           const portico_window_event *ev);

/* Advance the session by one deterministic frame of `dt_seconds` (<= 0 uses
 * 1/60 s): folds queued input, builds the UI frame, records host content,
 * submits onto the CPU or Vulkan offscreen canvas, and activates the snapshot.
 * Returns OPTICS_GFX_OK on success. */
[[nodiscard]] PORTICO_WINDOW_API optics_gfx_result
portico_window_headless_step(portico_window_headless *session, float dt_seconds);

/* Query the current physical pixel dimensions of the backing canvas/surface. */
PORTICO_WINDOW_API bool portico_window_headless_pixel_size(const portico_window_headless *session,
                                                           uint32_t *out_width,
                                                           uint32_t *out_height);

/* Copy the most recently presented frame as tightly-packed RGBA8 bytes
 * (width * height * 4 bytes) into `out_rgba`. */
[[nodiscard]] PORTICO_WINDOW_API optics_gfx_result portico_window_headless_read_pixels(
    const portico_window_headless *session, uint8_t *out_rgba, size_t byte_cap);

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
