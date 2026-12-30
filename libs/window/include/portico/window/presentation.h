/* Adapter for engines with asynchronous presentation. */
#ifndef PORTICO_WINDOW_PRESENTATION_H
#define PORTICO_WINDOW_PRESENTATION_H
#include <portico/window/host.h>

typedef enum portico_window_result : uint32_t {
    PORTICO_WINDOW_OK,
    PORTICO_WINDOW_RETRY,
    PORTICO_WINDOW_OUTDATED,
    PORTICO_WINDOW_SURFACE_LOST,
    PORTICO_WINDOW_DEVICE_LOST,
    PORTICO_WINDOW_FAILED
} portico_window_result;

/* Opaque role configuration carried with the size it describes. Wire
 * serials may wrap (including through zero). Only generation is ordered. */
typedef struct portico_window_frame_configure {
    uint64_t generation;
    uint32_t serial;
} portico_window_frame_configure;

/* Copy this metadata when publishing. No borrowed input crosses threads. */
typedef struct portico_window_ticket {
    portico_window_surface surface;
    portico_window_frame_configure configure;
    uint64_t pulse_token;
    int32_t width, height; /* logical dimensions */
    uint32_t clear_color;
    bool fractional_viewport, forced;
    /* The host can crop a larger backing buffer to the upper-left
     * surface.width x surface.height device pixels for this ticket. */
    bool crop_to_surface;
} portico_window_ticket;

/* Bracket just the native buffer commit. The backend serializes pending
 * geometry and configure acknowledgements with that exact commit.
 * Always pass the actual buffer dimensions to begin, including padding. */
typedef struct portico_window_commit {
    void *user;
    void (*begin)(void *user, uint32_t width, uint32_t height);
    void (*end)(void *user, bool committed);
} portico_window_commit;

typedef struct portico_window_timing {
    int64_t acquired, recorded, submitted, host_record_ns, queue_lock_ns, wsi_ns;
    int64_t resize_ns; /* part of acquisition, -1 when unmeasured */
} portico_window_timing;

/* Some compositors rotate presentation buffers. The native window keeps
 * upright coordinates while the adapter reports actual storage extents. */
typedef struct portico_window_buffer_info {
    uint32_t width, height;
    uint32_t quarter_turns;
} portico_window_buffer_info;

/* configure, publish, detach and shutdown run on the window thread.
 * claim and draw run on one consumer, joined before detach. A claimed
 * ticket lives until the next claim or detach. A newer publication can
 * supersede an unclaimed ticket. shutdown releases persistent resources. */
struct portico_window_presenter {
    void *user;
    bool threaded, has_content;
    /* Opt in to upper-left cropping. Check the published ticket before
     * using extra space. Exact-size buffers work on every backend. */
    bool crop_to_surface;
    portico_window_result (*configure)(void *user, const portico_window_surface *surface,
                                       const portico_window_ui_services *services, bool dark);
    /* Optional. Queried after configuration and before starting a worker. */
    portico_window_buffer_info (*buffer_info)(void *user);
    portico_window_result (*detach)(void *user);
    void (*shutdown)(void *user);
    bool (*publish)(void *user, const portico_window_ticket *ticket);
    const portico_window_ticket *(*claim)(void *user);
    portico_window_result (*draw)(void *user, const portico_window_commit *commit,
                                  portico_window_timing *timing);
};

#endif
