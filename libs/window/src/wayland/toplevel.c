/* One xdg_surface.configure closes a batch of independent role events.
 * Keep the applied snapshot visible until that boundary, even when only
 * the frame owner changes and the swapchain stays the same size. */
#include "wayland/internal.h"
#include <math.h>

PORTICO_WINDOW_API portico_window_state portico_window_get_state(void) {
    if (!g_active_pl || portico_window_headless__active())
        return (portico_window_state){};
    return g_active_pl->state;
}

PORTICO_WINDOW_API portico_window_frame_hints portico_window_get_frame_hints(void) {
    if (!g_active_pl || portico_window_headless__active())
        return (portico_window_frame_hints){};
    return g_active_pl->hints;
}

PORTICO_WINDOW_API bool portico_window_show_window_menu(int32_t x, int32_t y) {
    wp_platform *pl = g_active_pl;
    if (!pl || !pl->menu_press || !pl->seat || !pl->toplevel || portico_window_headless__active() ||
        !pl->hints.can_show_window_menu || pl->state.fullscreen ||
        pl->state.decoration != PORTICO_WINDOW_DECORATION_CLIENT)
        return false;
    xdg_toplevel_show_window_menu(pl->toplevel, pl->seat, pl->menu_serial, x, y);
    pl->menu_press = false;
    return true;
}

PORTICO_WINDOW_API void portico_window_start_move(void) {
    wp_platform *pl = g_active_pl;
    if (wp_has_grab(pl))
        xdg_toplevel_move(pl->toplevel, pl->seat, pl->press_serial);
}

PORTICO_WINDOW_API void portico_window_start_resize(portico_window_resize_edge edge) {
    wp_platform *pl = g_active_pl;
    if (!wp_has_grab(pl) || pl->state.decoration != PORTICO_WINDOW_DECORATION_CLIENT ||
        pl->state.maximized || pl->state.fullscreen || (pl->hints.constrained & edge))
        return;
    /* An invalid edge is a fatal xdg-shell protocol error. */
    switch (edge) {
    case PORTICO_WINDOW_RESIZE_TOP:
    case PORTICO_WINDOW_RESIZE_BOTTOM:
    case PORTICO_WINDOW_RESIZE_LEFT:
    case PORTICO_WINDOW_RESIZE_RIGHT:
    case PORTICO_WINDOW_RESIZE_TOP_LEFT:
    case PORTICO_WINDOW_RESIZE_TOP_RIGHT:
    case PORTICO_WINDOW_RESIZE_BOTTOM_LEFT:
    case PORTICO_WINDOW_RESIZE_BOTTOM_RIGHT:
        xdg_toplevel_resize(pl->toplevel, pl->seat, pl->press_serial, (uint32_t)edge);
        break;
    }
}

static bool wp_caption_active(const wp_platform *pl) {
    return pl && pl->caption_managed && !pl->pointer_lock_active &&
           pl->state.decoration == PORTICO_WINDOW_DECORATION_CLIENT && !pl->state.fullscreen &&
           !portico_window_headless__active();
}

static portico_window_caption_hit wp_caption_hit_test(wp_platform *pl, float x, float y,
                                                      portico_window_resize_edge *edge) {
    portico_window_caption_frame *f = &pl->caption_frame;
    const float border = pl->caption_resize_border > 0.0f ? pl->caption_resize_border
                                                          : PORTICO_WINDOW_CAPTION_DEFAULT_BORDER;
    f->width = (float)pl->width;
    f->height = (float)pl->height;
    f->border_x = border;
    f->border_y = border;
    f->scale = 1.0f;
    f->constrained = pl->hints.constrained;
    f->maximized = pl->state.maximized;
    f->fullscreen = pl->state.fullscreen;
    return portico_window_caption_hit_test(f, x, y, edge);
}

void wp_caption_update_cursor(wp_platform *pl) {
    if (!pl)
        return;
    bool any_held = false;
    for (unsigned i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; ++i)
        any_held |= (pl->held_by[i] != WP_SOURCE_NONE);
    portico_window_cursor shape = PORTICO_WINDOW_CURSOR_DEFAULT;
    if (wp_caption_active(pl) && pl->mouse.focused && !pl->state.maximized && !any_held) {
        portico_window_resize_edge edge = {};
        if (wp_caption_hit_test(pl, pl->mouse.position.x, pl->mouse.position.y, &edge) ==
            PORTICO_WINDOW_CAPTION_RESIZE)
            shape = portico_window_caption_resize_cursor(edge);
    }
    portico_window_cursor_frame(shape);
}

bool wp_caption_handle_primary_press(wp_platform *pl, wp_button_source source, float x, float y) {
    if (!wp_caption_active(pl) || !pl->seat || !pl->toplevel)
        return false;
    portico_window_resize_edge edge = {};
    const portico_window_caption_hit hit = wp_caption_hit_test(pl, x, y, &edge);
    if (hit == PORTICO_WINDOW_CAPTION_RESIZE) {
        pl->caption_last_click_ns = 0;
        xdg_toplevel_resize(pl->toplevel, pl->seat, pl->press_serial, (uint32_t)edge);
        return true;
    }
    if (hit == PORTICO_WINDOW_CAPTION_DRAG) {
        const int64_t now_ns = portico_window_now_ns();
        const float dx = x - pl->caption_last_click_x;
        const float dy = y - pl->caption_last_click_y;
        const bool is_double_click =
            pl->caption_last_click_ns > 0 && pl->caption_last_click_source == source &&
            now_ns >= pl->caption_last_click_ns &&
            (now_ns - pl->caption_last_click_ns) <= PORTICO_WINDOW_CAPTION_DOUBLE_CLICK_NS &&
            (dx * dx + dy * dy) <=
                (PORTICO_WINDOW_CAPTION_DOUBLE_CLICK_PX * PORTICO_WINDOW_CAPTION_DOUBLE_CLICK_PX);
        if (is_double_click && pl->state.can_maximize) {
            pl->caption_last_click_ns = 0;
            if (pl->state.maximized)
                xdg_toplevel_unset_maximized(pl->toplevel);
            else
                xdg_toplevel_set_maximized(pl->toplevel);
        } else {
            pl->caption_last_click_ns = now_ns;
            pl->caption_last_click_x = x;
            pl->caption_last_click_y = y;
            pl->caption_last_click_source = source;
            xdg_toplevel_move(pl->toplevel, pl->seat, pl->press_serial);
        }
        return true;
    }
    /* Clicking client content or the maximize button breaks any pending double-click. */
    pl->caption_last_click_ns = 0;
    return false;
}

bool wp_caption_handle_secondary_press(wp_platform *pl, uint32_t serial, float x, float y) {
    if (!wp_caption_active(pl) || !pl->seat || !pl->toplevel || !pl->hints.can_show_window_menu)
        return false;
    portico_window_resize_edge edge = {};
    if (wp_caption_hit_test(pl, x, y, &edge) != PORTICO_WINDOW_CAPTION_DRAG)
        return false;
    pl->caption_last_click_ns = 0;
    xdg_toplevel_show_window_menu(pl->toplevel, pl->seat, serial, (int32_t)x, (int32_t)y);
    return true;
}

PORTICO_WINDOW_API void
portico_window_set_caption_regions(const portico_window_set_caption_regions_opts *opts) {
    wp_platform *pl = g_active_pl;
    if (!pl || portico_window_headless__active())
        return;
    portico_window_caption_frame *f = &pl->caption_frame;
    f->drag_count = 0;
    f->maximize = (portico_window_rect){};
    pl->caption_resize_border = 0.0f;
    if (!opts) {
        pl->caption_managed = false;
        pl->caption_last_click_ns = 0;
        wp_caption_update_cursor(pl);
        return;
    }
    pl->caption_managed = true;
    if (!pl->state.fullscreen) {
        f->maximize = opts->maximize;
        pl->caption_resize_border = (isfinite(opts->resize_border) && opts->resize_border > 0.0f)
                                        ? opts->resize_border
                                        : 0.0f;
        if (opts->drag && opts->drag_count && opts->drag_count <= SIZE_MAX / sizeof *f->drag) {
            const size_t bytes = opts->drag_count * sizeof *f->drag;
            if (opts->drag_count > f->drag_capacity) {
                portico_window_rect *next = realloc(f->drag, bytes);
                if (next) {
                    f->drag = next;
                    f->drag_capacity = opts->drag_count;
                }
            }
            if (opts->drag_count <= f->drag_capacity) {
                memcpy(f->drag, opts->drag, bytes);
                f->drag_count = opts->drag_count;
            }
        }
    }
    wp_caption_update_cursor(pl);
}

static int initial_size(int requested, int bound) {
    return bound > 0 && requested > bound ? bound : requested;
}

/* Acknowledge exactly the configuration captured by the frame being
 * committed. A newer configure can arrive during acquire, rendering or
 * submission. Its serial belongs to a future buffer. Failed WSI presents
 * retry without sending the same serial twice. */
void wp_ack_frame(wp_platform *pl, portico_window_frame_configure configure) {
    if (configure.generation <= pl->acked_generation)
        return;
    xdg_surface_ack_configure(pl->xdg_surface, configure.serial);
    pl->acked_generation = configure.generation;
    pl->ack_pending_commit = true;
}

/* An unchanged, newly hidden, or no-damage state/hint configure can keep its
 * current buffer once every prior configure requiring a painted buffer has
 * actually committed. Otherwise an in-flight resize or failed present could
 * consume this ack with an older buffer. Caller holds surface_mutex when one
 * exists. */
bool wp_ack_compatible_locked(wp_platform *pl, portico_window_frame_configure configure) {
    if (configure.generation <= pl->acked_generation)
        return false;
    const bool compatible = pl->has_geometry_committed && !pl->ack_pending_commit &&
                            pl->acked_generation >= pl->required_paint_generation;
    if (compatible) {
        xdg_surface_ack_configure(pl->xdg_surface, configure.serial);
        pl->acked_generation = configure.generation;
    }
    return compatible;
}

static bool ack_current_buffer(wp_platform *pl) {
    if (!wp_try_surface(pl))
        return false;
    const bool compatible = wp_ack_compatible_locked(pl, pl->configure);
    if (pl->has_surface_mutex)
        pthread_mutex_unlock(&pl->surface_mutex);
    return compatible;
}

static void surface_configure(void *data, struct xdg_surface *surface, uint32_t serial) {
    wp_platform *pl = data;
    (void)surface;
    const portico_window_state old = pl->state;
    const portico_window_state next = pl->pending.state;
    /* A negotiated frame needs an actual decoration event before the first
     * buffer can be attached. Keep the startup deadline in effect until then. */
    if (next.decoration == PORTICO_WINDOW_DECORATION_NONE)
        return;
    ++pl->configure.generation;
    pl->configure.serial = serial;
    const portico_window_frame_hints before = pl->hints;
    const portico_window_frame_hints hints = pl->pending.hints;
    pl->hints = hints;
    pl->state = next;
    const bool mode_changed = old.decoration != next.decoration ||
                              old.maximized != next.maximized ||
                              old.fullscreen != next.fullscreen || before.tiled != hints.tiled;
    const bool resumed = before.suspended && !hints.suspended;
    const bool changed =
        mode_changed || old.activated != next.activated || old.resizing != next.resizing ||
        old.can_minimize != next.can_minimize || old.can_maximize != next.can_maximize ||
        before.constrained != hints.constrained || before.suspended != hints.suspended ||
        before.can_fullscreen != hints.can_fullscreen ||
        before.can_show_window_menu != hints.can_show_window_menu;

    /* A zero dimension delegates that axis to the client. Preserve the last
     * floating size through maximize -> fullscreen -> maximize -> restore. */
    bool initial = old.decoration == PORTICO_WINDOW_DECORATION_NONE;
    if (initial) {
        /* Bounds are advice for choosing a default, never a hard limit on
         * explicit sizes or subsequent user resizes. */
        pl->normal_w = initial_size(pl->width, pl->pending.bounds_w);
        pl->normal_h = initial_size(pl->height, pl->pending.bounds_h);
    } else if (!old.maximized && !old.fullscreen && !before.tiled) {
        pl->normal_w = pl->width;
        pl->normal_h = pl->height;
    }
    bool restore = initial || ((old.maximized || old.fullscreen || before.tiled) &&
                               !next.maximized && !next.fullscreen && !hints.tiled);
    int w = pl->pending.width > 0 ? pl->pending.width : (restore ? pl->normal_w : pl->width);
    int h = pl->pending.height > 0 ? pl->pending.height : (restore ? pl->normal_h : pl->height);
    pl->pending.width = pl->pending.height = 0;
    const bool resized = w != pl->width || h != pl->height;
    const bool must_paint = initial || resized || mode_changed || resumed;
    const bool keep_without_build =
        !must_paint && (hints.suspended || (!changed && !pl->configure_needs_build));
    if (must_paint) {
        pl->required_paint_generation = pl->configure.generation;
        pl->configure_needs_paint = true;
        pl->configure_needs_build = true;
    } else if (keep_without_build) {
        if (!ack_current_buffer(pl)) {
            pl->required_paint_generation = pl->configure.generation;
            pl->configure_needs_paint = true;
            pl->configure_needs_build = true;
        } else if (changed) {
            /* Newly suspended: run one build so the host observes the hint. */
            pl->configure_needs_build = true;
        }
    } else {
        /* Same-size, same-mode state or hint change (e.g. activated,
         * wm_capabilities, resizing, constrained). Defer ack_configure until
         * the next build decides whether pixels actually changed. */
        pl->configure_needs_build = true;
    }
    if (resized) {
        if (!initial && pl->pace_trace)
            wp_pace_trace_add(pl->pace_trace, (wp_pace_trace_sample){
                                                  .event = WP_PACE_TRACE_RESIZE,
                                                  .now_ns = portico_window_now_ns(),
                                                  .pulse_token = pl->pulse_token,
                                                  .resize = {.generation = pl->configure.generation,
                                                             .width = (uint32_t)w,
                                                             .height = (uint32_t)h},
                                              });
        pl->width = w;
        pl->height = h;
        /* Old logical drag rectangles cannot outlive a layout change. */
        pl->caption_frame.drag_count = 0;
        pl->caption_frame.maximize = (portico_window_rect){};
        atomic_store_explicit(&pl->resize_generation, pl->configure.generation,
                              memory_order_release);
        pl->resized = true;
        portico_window_emit_resize((uint32_t)w, (uint32_t)h);
    }
    if (pl->caption_managed)
        wp_caption_update_cursor(pl);
}

static void top_configure(void *data, struct xdg_toplevel *t, int32_t w, int32_t h,
                          struct wl_array *states) {
    (void)t;
    wp_platform *pl = data;
    pl->pending.width = w;
    pl->pending.height = h;
    portico_window_state *s = &pl->pending.state;
    portico_window_frame_hints *hints = &pl->pending.hints;
    hints->tiled = hints->constrained = 0;
    hints->suspended = false;
    s->maximized = s->fullscreen = s->activated = s->resizing = false;
    uint32_t *value;
    wl_array_for_each(value, states) {
        switch (*value) {
        case XDG_TOPLEVEL_STATE_TILED_LEFT:
            hints->tiled |= PORTICO_WINDOW_RESIZE_LEFT;
            break;
        case XDG_TOPLEVEL_STATE_TILED_RIGHT:
            hints->tiled |= PORTICO_WINDOW_RESIZE_RIGHT;
            break;
        case XDG_TOPLEVEL_STATE_TILED_TOP:
            hints->tiled |= PORTICO_WINDOW_RESIZE_TOP;
            break;
        case XDG_TOPLEVEL_STATE_TILED_BOTTOM:
            hints->tiled |= PORTICO_WINDOW_RESIZE_BOTTOM;
            break;
#ifdef XDG_TOPLEVEL_STATE_SUSPENDED_SINCE_VERSION
        case XDG_TOPLEVEL_STATE_SUSPENDED:
            hints->suspended = true;
            break;
#endif
#ifdef XDG_TOPLEVEL_STATE_CONSTRAINED_LEFT_SINCE_VERSION
        case XDG_TOPLEVEL_STATE_CONSTRAINED_LEFT:
            hints->constrained |= PORTICO_WINDOW_RESIZE_LEFT;
            break;
        case XDG_TOPLEVEL_STATE_CONSTRAINED_RIGHT:
            hints->constrained |= PORTICO_WINDOW_RESIZE_RIGHT;
            break;
        case XDG_TOPLEVEL_STATE_CONSTRAINED_TOP:
            hints->constrained |= PORTICO_WINDOW_RESIZE_TOP;
            break;
        case XDG_TOPLEVEL_STATE_CONSTRAINED_BOTTOM:
            hints->constrained |= PORTICO_WINDOW_RESIZE_BOTTOM;
            break;
#endif
        case XDG_TOPLEVEL_STATE_MAXIMIZED:
            s->maximized = true;
            break;
        case XDG_TOPLEVEL_STATE_FULLSCREEN:
            s->fullscreen = true;
            break;
        case XDG_TOPLEVEL_STATE_ACTIVATED:
            s->activated = true;
            break;
        case XDG_TOPLEVEL_STATE_RESIZING:
            s->resizing = true;
            break;
        }
    }
}

static void top_close(void *data, struct xdg_toplevel *t) {
    (void)t;
    portico_window_emit_close();
    ((wp_platform *)data)->running = false;
}

static void top_bounds(void *data, struct xdg_toplevel *t, int32_t w, int32_t h) {
    (void)t;
    wp_platform *pl = data;
    pl->pending.bounds_w = w;
    pl->pending.bounds_h = h;
}

static void top_wm_caps(void *data, struct xdg_toplevel *t, struct wl_array *caps) {
    (void)t;
    portico_window_state *s = &((wp_platform *)data)->pending.state;
    portico_window_frame_hints *hints = &((wp_platform *)data)->pending.hints;
    hints->can_fullscreen = hints->can_show_window_menu = false;
    s->can_minimize = s->can_maximize = false;
    uint32_t *cap;
    wl_array_for_each(cap, caps) {
        if (*cap == XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN)
            hints->can_fullscreen = true;
        if (*cap == XDG_TOPLEVEL_WM_CAPABILITIES_WINDOW_MENU)
            hints->can_show_window_menu = true;
        if (*cap == XDG_TOPLEVEL_WM_CAPABILITIES_MAXIMIZE)
            s->can_maximize = true;
        if (*cap == XDG_TOPLEVEL_WM_CAPABILITIES_MINIMIZE)
            s->can_minimize = true;
    }
}

static void decoration_configure(void *data, struct zxdg_toplevel_decoration_v1 *deco,
                                 uint32_t mode) {
    (void)deco;
    wp_platform *pl = data;
    pl->pending.state.decoration = mode == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE
                                       ? PORTICO_WINDOW_DECORATION_NATIVE
                                       : PORTICO_WINDOW_DECORATION_CLIENT;
}

bool wp_toplevel_init(wp_platform *pl, bool client_side_decorations) {
    static const struct xdg_surface_listener surface_listener = {.configure = surface_configure};
    static const struct xdg_toplevel_listener top_listener = {
        .configure = top_configure,
        .close = top_close,
        .configure_bounds = top_bounds,
        .wm_capabilities = top_wm_caps,
    };
    static const struct zxdg_toplevel_decoration_v1_listener deco_listener = {
        .configure = decoration_configure,
    };
    if (!pl->xdg_surface || xdg_surface_add_listener(pl->xdg_surface, &surface_listener, pl) < 0)
        return false;
    pl->toplevel = xdg_surface_get_toplevel(pl->xdg_surface);
    if (!pl->toplevel || xdg_toplevel_add_listener(pl->toplevel, &top_listener, pl) < 0)
        return false;
    const bool negotiate = pl->deco_mgr && !client_side_decorations;
    const bool legacy =
        xdg_toplevel_get_version(pl->toplevel) < XDG_TOPLEVEL_WM_CAPABILITIES_SINCE_VERSION;
    pl->pending.hints = (portico_window_frame_hints){
        .can_fullscreen = legacy,
        .can_show_window_menu = legacy,
    };
    pl->pending.state = (portico_window_state){
        .decoration = negotiate ? PORTICO_WINDOW_DECORATION_NONE : PORTICO_WINDOW_DECORATION_CLIENT,
        .can_minimize = legacy,
        .can_maximize = legacy,
    };
    /* Creating a decoration object lets the compositor override set_mode.
     * Hosts with integrated controls keep xdg-shell's default client ownership
     * by never negotiating a server frame for this toplevel. */
    if (negotiate) {
        pl->deco = zxdg_decoration_manager_v1_get_toplevel_decoration(pl->deco_mgr, pl->toplevel);
        if (!pl->deco || zxdg_toplevel_decoration_v1_add_listener(pl->deco, &deco_listener, pl) < 0)
            return false;
        zxdg_toplevel_decoration_v1_set_mode(pl->deco,
                                             ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }
    return true;
}

void wp_toplevel_destroy(wp_platform *pl) {
    free(pl->caption_frame.drag);
    pl->caption_frame.drag = nullptr;
    pl->caption_frame.drag_count = 0;
    pl->caption_frame.drag_capacity = 0;
    if (pl->deco)
        zxdg_toplevel_decoration_v1_destroy(pl->deco);
    if (pl->toplevel)
        xdg_toplevel_destroy(pl->toplevel);
    if (pl->xdg_surface)
        xdg_surface_destroy(pl->xdg_surface);
}
