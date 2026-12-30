/* Tablet protocol objects feed pointer events into the Wayland seat. */
#ifndef PORTICO_WINDOW_TABLET_WAYLAND_H
#define PORTICO_WINDOW_TABLET_WAYLAND_H

#ifdef PORTICO_WINDOW_BACKEND_WAYLAND

#include <portico/window/host.h>
#include <stdbool.h>
#include <stdint.h>
#include <wayland-client.h>

/* How the bridge writes pointer-shaped state into the host accumulator.
 * `user` is the platform. Button indices are PORTICO_WINDOW_BUTTON_*. */
struct zwp_tablet_tool_v2;

typedef struct portico_window_tablet_host {
    void *user;
    void (*motion)(void *user, double x, double y);
    void (*button)(void *user, int button, bool down);
    void (*serial)(void *user, uint32_t serial);
    /* The tool driving pointer semantics entered (`in`, with its
     * proximity_in serial) or left the surface. The host owns any per-tool
     * objects it creates here (the cursor-shape device) and drops them on
     * leave; the tool proxy stays valid until after the leave call. */
    void (*tool_proximity)(void *user, struct zwp_tablet_tool_v2 *tool, uint32_t serial, bool in);
} portico_window_tablet_host;

/* Copies the callbacks. The user pointer is borrowed until tablet reset. */
void portico_window_wayland__tablet_bind_manager(struct wl_registry *reg, uint32_t name,
                                                 uint32_t version,
                                                 const portico_window_tablet_host *host);

/* Bind in either registry order. Pass nullptr on seat removal to retire
 * tools and their cursor roles before releasing the wl_seat. */
void portico_window_wayland__tablet_set_seat(struct wl_seat *seat);

/* Fill the pen fields of `in` for this frame. */
void portico_window_wayland__tablet_fill_input(portico_window_input *in);

/* Drop all tablet state (backend teardown). */
void portico_window_wayland__tablet_reset(void);

#endif /* PORTICO_WINDOW_BACKEND_WAYLAND */
#endif /* PORTICO_WINDOW_TABLET_WAYLAND_H */
