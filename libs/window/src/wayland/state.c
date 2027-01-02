/* Thread-affine window control, scheduling and xdg activation. */
#include "wayland/internal.h"

void portico_window_request_animation_frame_wayland(void) {
    wp_platform *pl = g_active_pl;
    if (pl)
        pl->animation_frame_requested = true;
}

void portico_window_schedule_wake_ms_wayland(uint32_t delay_ms) {
    wp_platform *pl = g_active_pl;
    if (!pl)
        return;
    pl->wake_deadline_ns =
        portico_window_wake_merge(pl->wake_deadline_ns, portico_window_now_ns(), delay_ms);
}

void portico_window_set_frame_policy_wayland(portico_window_frame_policy policy) {
    wp_platform *pl = g_active_pl;
    if (pl)
        pl->frame_policy = policy;
}

bool portico_window_get_native_surface_wayland(portico_window_surface *out) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->display || !pl->surface)
        return false;
    const portico_window_surface_geometry geom = portico_window_surface_geometry_for(
        pl->width, pl->height, pl->scale, pl->viewport && pl->has_fractional_scale);
    *out = (portico_window_surface){
        .kind = PORTICO_WINDOW_SURFACE_WAYLAND,
        .display = pl->display,
        .window = pl->surface,
        .width = geom.buffer_w,
        .height = geom.buffer_h,
        .scale = pl->scale,
    };
    return true;
}

/* ------------------------------------------------------------------ */
/*  Window state (window/window.h)                                       */
/* ------------------------------------------------------------------ */

/* All portico_window_* APIs operate on g_active_pl — the platform the active
 * portico_window_run call owns. They are documented as thread-affine to
 * portico_window_run and a no-op when no app is active. Each maps directly to the
 * matching xdg_toplevel request; compositors honour them according to
 * their own policy (tiling WMs may ignore maximise / minimise requests). */

PORTICO_WINDOW_API void portico_window_minimize(void) {
    wp_platform *pl = g_active_pl;
    if (pl && pl->toplevel)
        xdg_toplevel_set_minimized(pl->toplevel);
}

PORTICO_WINDOW_API void portico_window_maximize(void) {
    wp_platform *pl = g_active_pl;
    if (pl && pl->toplevel)
        xdg_toplevel_set_maximized(pl->toplevel);
}

PORTICO_WINDOW_API void portico_window_unmaximize(void) {
    wp_platform *pl = g_active_pl;
    if (pl && pl->toplevel)
        xdg_toplevel_unset_maximized(pl->toplevel);
}

PORTICO_WINDOW_API void portico_window_fullscreen(void) {
    wp_platform *pl = g_active_pl;
    if (pl && pl->toplevel)
        xdg_toplevel_set_fullscreen(pl->toplevel, nullptr);
}

PORTICO_WINDOW_API void portico_window_unfullscreen(void) {
    wp_platform *pl = g_active_pl;
    if (pl && pl->toplevel)
        xdg_toplevel_unset_fullscreen(pl->toplevel);
}

PORTICO_WINDOW_API void portico_window_restore(void) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->toplevel)
        return;
    xdg_toplevel_unset_maximized(pl->toplevel);
    xdg_toplevel_unset_fullscreen(pl->toplevel);
}

PORTICO_WINDOW_API bool portico_window_activate_with_token(const char *token) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->activation || !pl->surface || !token || !*token)
        return false;
    xdg_activation_v1_activate(pl->activation, token, pl->surface);
    return true;
}

PORTICO_WINDOW_API void portico_window_focus(void) {
    /* Wayland clients cannot activate themselves; the compositor is the
     * arbiter. Provide the hook for symmetry with future Win32/Cocoa
     * backends where it works. */
    (void)0;
}

PORTICO_WINDOW_API void portico_window_close(void) {
    if (portico_window_headless__active()) {
        portico_window_headless__close();
        return;
    }
    wp_platform *pl = g_active_pl;
    if (pl)
        pl->running = false;
}

PORTICO_WINDOW_API void portico_window_set_title(const char *title) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->toplevel || !title)
        return;
    xdg_toplevel_set_title(pl->toplevel, title);
}

PORTICO_WINDOW_API void portico_window_set_min_size(const portico_window_set_min_size_opts *opts) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->toplevel || !opts)
        return;
    xdg_toplevel_set_min_size(pl->toplevel, opts->width, opts->height);
}

PORTICO_WINDOW_API void portico_window_set_max_size(const portico_window_set_max_size_opts *opts) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->toplevel || !opts)
        return;
    xdg_toplevel_set_max_size(pl->toplevel, opts->width, opts->height);
}

PORTICO_WINDOW_API bool portico_window_get_geometry(int32_t *out_width, int32_t *out_height) {
    if (portico_window_headless__active())
        return portico_window_headless__get_geometry(out_width, out_height);
    wp_platform *pl = g_active_pl;
    if (!pl)
        return false;
    if (out_width)
        *out_width = pl->width;
    if (out_height)
        *out_height = pl->height;
    return true;
}

struct portico_window_token_capture {
    char token[512];
    bool done;
};

static void xdg_activation_token_done(void *data, struct xdg_activation_token_v1 *token,
                                      const char *token_str) {
    struct portico_window_token_capture *cap = data;
    if (token_str && token_str[0]) {
        strncpy(cap->token, token_str, sizeof(cap->token) - 1);
        cap->token[sizeof(cap->token) - 1] = '\0';
    }
    cap->done = true;
    (void)token;
}

static const struct xdg_activation_token_v1_listener activation_token_listener = {
    .done = xdg_activation_token_done,
};

PORTICO_WINDOW_API int
portico_window_create_activation_token(const portico_window_create_activation_token_opts *opts) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->activation || !pl->surface || !opts || !opts->out_buf || opts->out_cap == 0)
        return -1;
    const char *app_id = opts->app_id;
    char *out_buf = opts->out_buf;
    size_t out_cap = opts->out_cap;

    struct wl_event_queue *queue = wl_display_create_queue(pl->display);
    if (!queue)
        return -1;

    struct xdg_activation_token_v1 *token = xdg_activation_v1_get_activation_token(pl->activation);
    if (!token) {
        wl_event_queue_destroy(queue);
        return -1;
    }

    wl_proxy_set_queue((struct wl_proxy *)token, queue);

    struct portico_window_token_capture cap = {};
    xdg_activation_token_v1_add_listener(token, &activation_token_listener, &cap);

    if (pl->seat && pl->last_serial)
        xdg_activation_token_v1_set_serial(token, pl->last_serial, pl->seat);
    xdg_activation_token_v1_set_surface(token, pl->surface);
    if (app_id && *app_id)
        xdg_activation_token_v1_set_app_id(token, app_id);
    xdg_activation_token_v1_commit(token);
    wl_display_flush(pl->display);

    /* Dedicated event queue dispatch with bounded polling to prevent deadlock
     * while completely isolating the token receipt from the main UI event queue. */
    int display_fd = wl_display_get_fd(pl->display);
    struct pollfd pfd = {.fd = display_fd, .events = POLLIN};
    int retries = 50; /* ~1 second maximum */
    while (!cap.done && retries-- > 0) {
        if (wl_display_dispatch_queue_pending(pl->display, queue) > 0) {
            if (cap.done)
                break;
            continue;
        }
        wl_display_flush(pl->display);
        int pr = poll(&pfd, 1, 20);
        if (pr <= 0)
            continue;
        if (wl_display_dispatch_queue(pl->display, queue) == -1)
            break;
    }

    xdg_activation_token_v1_destroy(token);
    wl_event_queue_destroy(queue);

    if (cap.done && cap.token[0]) {
        strncpy(out_buf, cap.token, out_cap - 1);
        out_buf[out_cap - 1] = '\0';
        return 0;
    }
    return -1;
}

/* Internal seam for linux/file_dialog_portal.c (hidden visibility): while a
 * modal portal dialog waits for its D-Bus answer, the wait loop must keep
 * dispatching our display or xdg_wm_base pings go unanswered and the
 * compositor marks the window unresponsive. NULL when no app is running. */
struct wl_display *portico_window_wayland__display(void) {
    return g_active_pl ? g_active_pl->display : nullptr;
}

/* The exported xdg-foreign handle for the active window ("wayland:<handle>"
 * is composed by the caller), or NULL when unavailable. */
const char *portico_window_wayland__foreign_handle(void) {
    return (g_active_pl && g_active_pl->foreign_handle[0]) ? g_active_pl->foreign_handle : nullptr;
}
