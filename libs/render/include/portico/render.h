/* Portico's optional adapter for Optics presentation and offscreen rendering.
 * The adapter manages device and surface references, frame submission and
 * readback. The window library owns the native handles and event loop. */
#ifndef PORTICO_RENDER_H
#define PORTICO_RENDER_H
#include <optics/gfx.h>
#include <portico/window.h>
#ifdef __cplusplus
extern "C" {
#endif
#if defined(_WIN32) && !defined(PORTICO_RENDER_STATIC)
#ifdef PORTICO_RENDER_BUILDING
#define PORTICO_RENDER_API __declspec(dllexport)
#else
#define PORTICO_RENDER_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define PORTICO_RENDER_API __attribute__((visibility("default")))
#else
#define PORTICO_RENDER_API
#endif

#define PORTICO_RENDER_VERSION_MAJOR 0
#define PORTICO_RENDER_VERSION_MINOR 0
#define PORTICO_RENDER_VERSION_PATCH 138

/* Version fields occupy bits 16–23, 8–15 and 0–7. */
#define PORTICO_RENDER_VERSION_NUMBER                                                              \
    (((uint32_t)PORTICO_RENDER_VERSION_MAJOR << 16) |                                              \
     ((uint32_t)PORTICO_RENDER_VERSION_MINOR << 8) | (uint32_t)PORTICO_RENDER_VERSION_PATCH)

PORTICO_RENDER_API void portico_render_version(int *major, int *minor, int *patch);
PORTICO_RENDER_API uint32_t portico_render_version_number(void);
/* Requires the same major and at least the requested (minor, patch).
 * Pre-1.0 ABI compatibility requires an exact version match. */
PORTICO_RENDER_API bool portico_render_version_check(int major, int minor, int patch);
PORTICO_RENDER_API const char *portico_render_version_string(void);
typedef struct portico_render_start_info {
    optics_gfx_device *device; /* borrowed until teardown, nullptr on CPU    */
    float scale;               /* device-pixel ratio at startup              */
    bool dark;                 /* resolved colour scheme (forced or system)  */
    portico_window_ui_services services;
} portico_render_start_info;

/* ================================================================== */
/*  The UI host                                                        */
/* ================================================================== */

/* Immutable visuals of one built frame; owned and defined by the UI layer. */
typedef struct portico_render_snapshot portico_render_snapshot;

#define PORTICO_RENDER_DAMAGE_RECTS_CAPACITY 64

typedef struct portico_render_host {
    portico_window_ui_host window;
    /* The adapter starts the UI host before application resources. A failed
     * start aborts setup. After a successful start, stop runs before destroy.
     * Release the UI's resources in destroy after the adapter has waited for
     * any GPU work. A native surface may already have been detached. */
    bool (*start)(void *user, const portico_render_start_info *info);
    void (*stop)(void *user);
    void (*destroy)(void *user);

    /* Logical-pixel damage of the frame just built. Returns the number of
     * rectangles written; 0 means "everything". */
    uint32_t (*damage_rects)(void *user, optics_gfx_rect *rects, uint32_t capacity);

    /* Presentation. */
    optics_gfx_result (*snapshot_create)(void *user, portico_render_snapshot **out);
    optics_gfx_result (*snapshot_submit)(const portico_render_snapshot *snapshot,
                                         optics_gfx_canvas *canvas);
    optics_gfx_result (*snapshot_activate)(void *user, portico_render_snapshot *snapshot);
    portico_render_snapshot *(*snapshot_retain)(portico_render_snapshot *snapshot);
    void (*snapshot_release)(portico_render_snapshot *snapshot);

} portico_render_host;

/* Record host content into a borrowed encoder (ADR-0127). The adapter
 * compiles an immutable display list and replays it before the UI snapshot.
 * For logical coordinates, pass `scale` as both factors in the descriptor
 * for optics_gfx_encoder_scale. Record glyphs at the same scale.
 *
 * In portico_render_run the window layer schedules frames. Without prepare,
 * record runs on the window thread before publication. A worker may acquire
 * and present the frame later. A newer publication can supersede a pending
 * frame. */
typedef void (*portico_render_record_fn)(optics_gfx_encoder *enc, float scale, void *user);

/* Prepare offscreen targets, compute results or a custom pass after GPU
 * frame acquisition and before the primary Canvas pass. The borrowed frame
 * is in OPTICS_GFX_FRAME_STATE_RECORDING with no active pass. End any pass
 * you open and leave submission and presentation to the adapter.
 *
 * In portico_render_run, installing prepare selects inline presentation on
 * the window thread. The adapter calls prepare, then record if supplied,
 * then replays the display list. In a headless session, record runs before
 * acquisition. Only GPU sessions invoke prepare, before replay. */
typedef void (*portico_render_prepare_fn)(optics_gfx_frame *frame, optics_gfx_canvas *canvas,
                                          optics_gfx_device *device, float scale, void *user);

/* The adapter calls start after the UI host starts and before the first
 * frame. Returning false aborts setup. Once setup succeeds, stop runs before
 * the UI host stops and the adapter releases its device reference. A CPU
 * headless session passes nullptr for the device.
 *
 * Android surface replacement can preserve the device and application
 * resources. Opting into device recovery allows a stop followed by a fresh
 * start on a replacement device within the same window loop. */
typedef bool (*portico_render_start_fn)(optics_gfx_device *device, void *user);
typedef void (*portico_render_stop_fn)(optics_gfx_device *device, void *user);

/* The window layer delivers events to on_event in arrival order on the
 * thread running portico_render_run, before folding input for the frame.
 * Return PORTICO_WINDOW_EVENT_PASS to deliver a possibly edited event or
 * PORTICO_WINDOW_EVENT_DROP to consume it (see <portico/window/event.h>).
 *
 * CLOSE, RESIZE, SCALE, FOCUS, RESUMED and PAUSED are observe-only. They
 * carry PORTICO_WINDOW_EVENT_F_UNDROPPABLE. On Android a resume may arrive
 * before the first surface. Use PORTICO_WINDOW_EVENT_RESUMED and
 * PORTICO_WINDOW_EVENT_PAUSED for application activity, and start and stop
 * for resources tied to the device. */
typedef struct portico_render_opts {
    const char *title;             /* window title (UTF-8, optional)       */
    const char *app_id;            /* Wayland desktop app ID (optional)    */
    int32_t width;                 /* initial logical width (0 = default)  */
    int32_t height;                /* initial logical height (0 = default) */
    bool dark;                     /* force dark; false = follow system    */
    const portico_render_host *ui; /* Optional snapshot producer; nullptr = canvas only */
    bool log_raw;                  /* debug raw input events to stderr     */
    bool no_clear;                 /* skip canvas clear; preserves content rendered in prepare */
    bool
        client_side_decorations; /* Wayland host draws its own controls, without negotiating SSD. */
    portico_window_event_fn on_event;  /* pre-fold event interception (optional, ADR-0107) */
    portico_render_start_fn start;     /* resource setup before first frame (optional) */
    portico_render_stop_fn stop;       /* release application resources (optional) */
    portico_render_record_fn record;   /* host display list below the UI (optional) */
    portico_render_prepare_fn prepare; /* pre-canvas frame compute/render pass (optional) */
    void *user;                        /* opaque pointer passed to callbacks */
} portico_render_opts;

[[nodiscard]] PORTICO_RENDER_API int portico_render_run(const portico_render_opts *opts);
#ifdef __cplusplus
}
#endif
#endif
