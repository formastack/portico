/* wayland/data.c — Wayland data transfer: clipboard (wl_data_device), primary
 * selection, asynchronous offer reads and drag-and-drop.
 *
 * Everything here answers to the seat owned by wayland/seat.c and delivers its
 * results to the UI host on the window main thread. */

#include "wayland/internal.h"
#include <fcntl.h>

/* Position and activity use ordinary pointer dispatch. The host receives
 * the payload separately through its drop callback after the read. */
static bool wp_emit_dnd(wp_platform *pl, double x, double y, bool active) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_DND,
                               .dnd = {.x = (float)x, .y = (float)y, .active = active}};
    if (!portico_window__event_seam_emit(&ev))
        return false;
    pl->acc.cx = ev.dnd.x;
    pl->acc.cy = ev.dnd.y;
    return true;
}

/* ------------------------------------------------------------------ */
/*  Clipboard (wl_data_device) — bridges portico_ui_clipboard to the selection */
/* ------------------------------------------------------------------ */

/* Offers announce their MIME types via offer events before the
 * selection/enter event binds them; accumulate into the pending slot and
 * move the record when the offer is bound (ddev_selection / ddev_enter). */
static struct wp_offer_mimes *offer_mime_slot(wp_platform *pl, struct wl_data_offer *off) {
    if (pl->pending_offer_mimes.offer == off)
        return &pl->pending_offer_mimes;
    if (pl->selection_offer_mimes.offer == off)
        return &pl->selection_offer_mimes;
    if (pl->dnd_offer_mimes.offer == off)
        return &pl->dnd_offer_mimes;
    return nullptr;
}

static void doffer_offer(void *data, struct wl_data_offer *off, const char *mime) {
    wp_platform *pl = data;
    struct wp_offer_mimes *slot = offer_mime_slot(pl, off);
    if (!slot)
        return;
    if (strcmp(mime, "text/uri-list") == 0)
        slot->uri_list = true;
    else if (strcmp(mime, "x-special/gnome-copied-files") == 0)
        slot->gnome_copied_files = true;
    else if (strcmp(mime, "text/plain;charset=utf-8") == 0)
        slot->text_utf8 = true;
    else if (strcmp(mime, "text/plain") == 0)
        slot->text_plain = true;
}
static void doffer_source_actions(void *d, struct wl_data_offer *o, uint32_t a) {
    (void)d;
    (void)o;
    (void)a;
}
static void doffer_action(void *d, struct wl_data_offer *o, uint32_t a) {
    struct wp_offer_mimes *slot = offer_mime_slot(d, o);
    if (slot)
        slot->action = a;
}
static const struct wl_data_offer_listener data_offer_listener = {
    .offer = doffer_offer,
    .source_actions = doffer_source_actions,
    .action = doffer_action,
};

/* The compositor announces a new offer object before selection/enter. */
static void ddev_data_offer(void *data, struct wl_data_device *dev, struct wl_data_offer *offer) {
    wp_platform *pl = data;
    (void)dev;
    /* A previous offer that was announced but never bound (no selection /
     * enter referenced it) is ours to destroy, or it leaks. */
    if (pl->pending_offer_mimes.offer && pl->pending_offer_mimes.offer != offer)
        wl_data_offer_destroy(pl->pending_offer_mimes.offer);
    pl->pending_offer_mimes = (struct wp_offer_mimes){.offer = offer};
    wl_data_offer_add_listener(offer, &data_offer_listener, pl);
}
static void ddev_selection(void *data, struct wl_data_device *dev, struct wl_data_offer *offer) {
    wp_platform *pl = data;
    (void)dev;
    if (pl->selection_offer && pl->selection_offer != offer)
        wl_data_offer_destroy(pl->selection_offer);
    pl->selection_offer = offer; /* may be NULL when selection is cleared */
    pl->selection_offer_mimes = (struct wp_offer_mimes){.offer = offer};
    if (offer && pl->pending_offer_mimes.offer == offer) {
        pl->selection_offer_mimes = pl->pending_offer_mimes;
        pl->pending_offer_mimes = (struct wp_offer_mimes){};
    }
}

/* Strongest readable text MIME on the offer, or NULL when it carries no
 * text we can use (image-only drags, …). uri-list is preferred for file
 * drags; utf-8 text beats legacy text/plain. */
static const char *offer_pick_mime(const struct wp_offer_mimes *m) {
    if (m->gnome_copied_files)
        return "x-special/gnome-copied-files";
    if (m->uri_list)
        return "text/uri-list";
    if (m->text_utf8)
        return "text/plain;charset=utf-8";
    if (m->text_plain)
        return "text/plain";
    return nullptr;
}

static void ddev_enter(void *d, struct wl_data_device *dev, uint32_t s, struct wl_surface *su,
                       wl_fixed_t x, wl_fixed_t y, struct wl_data_offer *o) {
    (void)dev;
    (void)su;
    wp_platform *pl = d;
    pl->dnd_inside = true;
    pl->dnd_pos = (portico_window_point){wl_fixed_to_double(x), wl_fixed_to_double(y)};
    (void)wp_emit_dnd(pl, pl->dnd_pos.x, pl->dnd_pos.y, true);
    if (pl->dnd_offer != o) {
        if (pl->dnd_offer)
            wl_data_offer_destroy(pl->dnd_offer);
        pl->dnd_offer = o;
        pl->dnd_offer_mimes = (struct wp_offer_mimes){.offer = o};
        if (o && pl->pending_offer_mimes.offer == o) {
            pl->dnd_offer_mimes = pl->pending_offer_mimes;
            pl->pending_offer_mimes = (struct wp_offer_mimes){};
        }
    }
    if (o) {
        /* Real MIME negotiation: accept only when the drag carries a text
         * type we can read; otherwise leave the offer un-accepted and the
         * compositor shows the not-allowed cursor. */
        const char *mime = offer_pick_mime(&pl->dnd_offer_mimes);
        if (mime && pl->ui && pl->ui->drop && !pl->dnd_job_offer) {
            wl_data_offer_accept(o, s, mime);
            if (wl_data_offer_get_version(o) >= WL_DATA_OFFER_SET_ACTIONS_SINCE_VERSION)
                wl_data_offer_set_actions(o, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY,
                                          WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
        }
    }
}
static void ddev_leave(void *d, struct wl_data_device *dev) {
    (void)dev;
    wp_platform *pl = d;
    pl->dnd_inside = false;
    (void)wp_emit_dnd(pl, pl->dnd_pos.x, pl->dnd_pos.y, false);
    if (pl->dnd_offer) {
        wl_data_offer_destroy(pl->dnd_offer);
        pl->dnd_offer = nullptr;
        pl->dnd_offer_mimes = (struct wp_offer_mimes){};
    }
}
static void ddev_motion(void *d, struct wl_data_device *dev, uint32_t t, wl_fixed_t x,
                        wl_fixed_t y) {
    (void)dev;
    (void)t;
    wp_platform *pl = d;
    pl->dnd_pos = (portico_window_point){wl_fixed_to_double(x), wl_fixed_to_double(y)};
    (void)wp_emit_dnd(pl, pl->dnd_pos.x, pl->dnd_pos.y, true);
}
static void ddev_drop(void *d, struct wl_data_device *dev) {
    (void)dev;
    wp_platform *pl = d;
    if (pl->dnd_offer) {
        /* Keep the offer alive until the window thread receives the drop. */
        const char *mime = offer_pick_mime(&pl->dnd_offer_mimes);
        bool started = false;
        const bool copy =
            wl_data_offer_get_version(pl->dnd_offer) < WL_DATA_OFFER_ACTION_SINCE_VERSION ||
            pl->dnd_offer_mimes.action == WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;
        if (copy && mime && pl->ui && pl->ui->drop && !pl->dnd_job_offer) {
            int fds[2];
            if (pipe2(fds, O_CLOEXEC) == 0) {
                portico_window_fd_open_record(fds[1], WINDOW_FD_PIPE_WRITE);
                portico_window_fd_open_record(fds[0], WINDOW_FD_PIPE_READ);
                wl_data_offer_receive(pl->dnd_offer, mime, fds[1]);
                portico_window_fd_close_record(fds[1], WINDOW_FD_PIPE_WRITE);
                wl_display_flush(pl->display);
                started = wp_transfer_read(pl, fds[0], true, strcmp(mime, "text/uri-list") == 0);
                if (!started)
                    portico_window_fd_close_record(fds[0], WINDOW_FD_PIPE_READ);
                else
                    pl->dnd_job_offer = pl->dnd_offer;
            }
        }
        if (!started) {
            /* Destroying without finish reports an unsuccessful drop. */
            wl_data_offer_destroy(pl->dnd_offer);
        }
        pl->dnd_offer = nullptr;
        pl->dnd_offer_mimes = (struct wp_offer_mimes){};
    }
    pl->dnd_inside = false;
}
static const struct wl_data_device_listener data_device_listener = {
    .data_offer = ddev_data_offer,
    .enter = ddev_enter,
    .leave = ddev_leave,
    .motion = ddev_motion,
    .drop = ddev_drop,
    .selection = ddev_selection,
};

/* Our outgoing selection: write the stored buffer when a reader asks. */
static void dsource_send(void *data, struct wl_data_source *src, const char *mime, int32_t fd) {
    wp_platform *pl = data;
    (void)src;
    /* The compositor hands the destination's pipe write end to us; it is
     * ours to close on every path (adopted here, released by the wrapper). */
    portico_window_fd_open_record(fd, WINDOW_FD_SELECTION_WRITE);
    const char *p = pl->copy_buf;
    size_t left = pl->copy_len;

    if (p && mime && strcmp(mime, "text/uri-list") == 0) {
        if (left >= 5 && strncmp(p, "copy\n", 5) == 0) {
            p += 5;
            left -= 5;
        } else if (left >= 4 && strncmp(p, "cut\n", 4) == 0) {
            p += 4;
            left -= 4;
        }
    }

    wp_transfer_write(pl, fd, WINDOW_FD_SELECTION_WRITE, p, left);
}
static void dsource_cancelled(void *data, struct wl_data_source *src) {
    wp_platform *pl = data;
    wl_data_source_destroy(src);
    if (pl->copy_source == src)
        pl->copy_source = nullptr;
}
static void dsource_target(void *d, struct wl_data_source *s, const char *m) {
    (void)d;
    (void)s;
    (void)m;
}
/* v3 events. A selection source is never a drag source, so these cannot
 * legitimately arrive — but libwayland aborts the process when ANY event lands
 * on a NULL listener slot, and the data_device_manager is bound at v3, which
 * makes them dispatchable. No-op beats a crash on a compositor that answers
 * loosely. */
static void dsource_dnd_drop_performed(void *d, struct wl_data_source *s) {
    (void)d;
    (void)s;
}
static void dsource_dnd_finished(void *d, struct wl_data_source *s) {
    (void)d;
    (void)s;
}
static void dsource_action(void *d, struct wl_data_source *s, uint32_t action) {
    (void)d;
    (void)s;
    (void)action;
}
static const struct wl_data_source_listener data_source_listener = {
    .target = dsource_target,
    .send = dsource_send,
    .cancelled = dsource_cancelled,
    .dnd_drop_performed = dsource_dnd_drop_performed,
    .dnd_finished = dsource_dnd_finished,
    .action = dsource_action,
};

/* Outgoing Drag-and-Drop source (ADR-0086) */
static const portico_window_drag_actions drag_actions = {
    .copy = WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY,
    .move = WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE,
    .ask = WL_DATA_DEVICE_MANAGER_DND_ACTION_ASK,
};

static void drag_source_cleanup(wp_platform *pl) {
    if (pl->drag_source) {
        wl_data_source_destroy(pl->drag_source);
        pl->drag_source = nullptr;
    }
    free(pl->drag_text_buf);
    pl->drag_text_buf = nullptr;
    pl->drag_text_len = 0;
    pl->drag_action = WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE;
    pl->drag_info = (portico_window_drag){};
}

static void drag_source_end(wp_platform *pl, uint32_t action) {
    const portico_window_drag drag = pl->drag_info;
    drag_source_cleanup(pl);
    portico_window_drag_complete(drag_actions, drag, action);
}

static void drag_source_send(void *data, struct wl_data_source *src, const char *mime, int32_t fd) {
    wp_platform *pl = data;
    (void)src;
    portico_window_fd_open_record(fd, WINDOW_FD_DRAG_WRITE);
    if (pl->drag_info.callbacks.provide_data) {
        /* A dynamic source takes ownership and may close the fd later. */
        portico_window_fd_release_record(WINDOW_FD_DRAG_WRITE);
        pl->drag_info.callbacks.provide_data(mime, fd, pl->drag_info.callbacks.user);
    } else if (pl->drag_text_buf && pl->drag_text_len) {
        const char *p = pl->drag_text_buf;
        size_t left = pl->drag_text_len;
        if (p && mime && strcmp(mime, "text/uri-list") == 0 && p[0] == '/') {
            char uri[4096];
            int n = snprintf(uri, sizeof(uri), "file://%s\r\n", p);
            if (n > 0 && (size_t)n < sizeof(uri)) {
                wp_transfer_write(pl, fd, WINDOW_FD_DRAG_WRITE, uri, (size_t)n);
                return;
            }
        }
        wp_transfer_write(pl, fd, WINDOW_FD_DRAG_WRITE, p, left);
    } else {
        portico_window_fd_close_record(fd, WINDOW_FD_DRAG_WRITE);
    }
}

static void drag_source_cancelled(void *data, struct wl_data_source *src) {
    wp_platform *pl = data;
    (void)src;
    drag_source_end(pl, WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE);
}

static void drag_source_target(void *d, struct wl_data_source *s, const char *m) {
    (void)d;
    (void)s;
    (void)m;
}

static void drag_source_dnd_drop_performed(void *data, struct wl_data_source *src) {
    (void)data;
    (void)src;
}

static void drag_source_dnd_finished(void *data, struct wl_data_source *src) {
    wp_platform *pl = data;
    (void)src;
    drag_source_end(pl, pl->drag_action);
}

static void drag_source_action(void *data, struct wl_data_source *src, uint32_t dnd_action) {
    (void)src;
    wp_platform *pl = data;
    pl->drag_action = dnd_action;
}

static const struct wl_data_source_listener drag_source_listener = {
    .target = drag_source_target,
    .send = drag_source_send,
    .cancelled = drag_source_cancelled,
    .dnd_drop_performed = drag_source_dnd_drop_performed,
    .dnd_finished = drag_source_dnd_finished,
    .action = drag_source_action,
};

PORTICO_WINDOW_API int portico_window_dnd_start(const portico_window_dnd_source *source) {
    wp_platform *pl = g_active_pl;
    if (!wp_has_grab(pl) || !pl->data_device_mgr || !pl->data_device || !pl->surface || !source ||
        pl->drag_source ||
        wl_data_device_manager_get_version(pl->data_device_mgr) <
            WL_DATA_SOURCE_SET_ACTIONS_SINCE_VERSION)
        return -1;
    const uint32_t actions = portico_window_drag_offer(drag_actions, source->actions);
    if (!actions)
        return -1;

    if (!source->callbacks.provide_data && !portico_window_drag_has_text(source))
        return -1;
    char *copy = nullptr;
    if (!source->callbacks.provide_data) {
        copy = malloc(source->static_text_len + 1);
        if (!copy)
            return -1;
        memcpy(copy, source->static_text, source->static_text_len);
        copy[source->static_text_len] = '\0';
    }
    struct wl_data_source *drag = wl_data_device_manager_create_data_source(pl->data_device_mgr);
    if (!drag) {
        free(copy);
        return -1;
    }
    pl->drag_source = drag;
    pl->drag_info =
        (portico_window_drag){.actions = source->actions, .callbacks = source->callbacks};
    pl->drag_text_buf = copy;
    pl->drag_text_len = copy ? source->static_text_len : 0;

    wl_data_source_add_listener(pl->drag_source, &drag_source_listener, pl);

    if (source->mime_count > 0 && source->mime_types) {
        for (uint32_t i = 0; i < source->mime_count; i++) {
            if (source->mime_types[i])
                wl_data_source_offer(pl->drag_source, source->mime_types[i]);
        }
    } else {
        if (copy && copy[0] == '/') {
            wl_data_source_offer(pl->drag_source, "text/uri-list");
        }
        wl_data_source_offer(pl->drag_source, "text/plain;charset=utf-8");
        wl_data_source_offer(pl->drag_source, "text/plain");
        wl_data_source_offer(pl->drag_source, "UTF8_STRING");
    }

    wl_data_source_set_actions(pl->drag_source, actions);
    wl_data_device_start_drag(pl->data_device, pl->drag_source, pl->surface, nullptr,
                              pl->press_serial);
    return 0;
}

PORTICO_WINDOW_API bool portico_window_dnd_is_active(void) {
    wp_platform *pl = g_active_pl;
    return pl && (pl->drag_source || pl->dnd_inside);
}

PORTICO_WINDOW_API void portico_window_dnd_cancel(void) {
    wp_platform *pl = g_active_pl;
    if (pl && pl->drag_source) {
        drag_source_end(pl, WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE);
    }
}

void wp_maybe_create_data_device(wp_platform *pl) {
    if (pl->data_device || !pl->data_device_mgr || !pl->seat)
        return;
    pl->data_device = wl_data_device_manager_get_data_device(pl->data_device_mgr, pl->seat);
    if (pl->data_device)
        wl_data_device_add_listener(pl->data_device, &data_device_listener, pl);
}

/* ------------------------------------------------------------------ */
/*  Primary selection (zwp_primary_selection_unstable_v1)                */
/* ------------------------------------------------------------------ */

/* The X11-style middle-click clipboard, mirrored from wp_clip_set_text and
 * read on middle-button press (primsel_paste, called from ptr_button).
 * Same offer/MIME machinery as the clipboard, with its own pending/bound
 * slots (primary offers are a different object type, tracked through the
 * shared wp_offer_mimes identity cookie). */

static struct wp_offer_mimes *primsel_mime_slot(wp_platform *pl,
                                                struct zwp_primary_selection_offer_v1 *off) {
    if ((struct zwp_primary_selection_offer_v1 *)pl->primsel_pending_mimes.offer == off)
        return &pl->primsel_pending_mimes;
    if ((struct zwp_primary_selection_offer_v1 *)pl->primsel_offer_mimes.offer == off)
        return &pl->primsel_offer_mimes;
    return nullptr;
}

static void poffer_offer(void *data, struct zwp_primary_selection_offer_v1 *off, const char *mime) {
    wp_platform *pl = data;
    struct wp_offer_mimes *slot = primsel_mime_slot(pl, off);
    if (!slot)
        return;
    if (strcmp(mime, "text/plain;charset=utf-8") == 0)
        slot->text_utf8 = true;
    else if (strcmp(mime, "text/plain") == 0)
        slot->text_plain = true;
}
static const struct zwp_primary_selection_offer_v1_listener primary_offer_listener = {
    .offer = poffer_offer,
};

static void pdev_data_offer(void *data, struct zwp_primary_selection_device_v1 *dev,
                            struct zwp_primary_selection_offer_v1 *offer) {
    wp_platform *pl = data;
    (void)dev;
    /* A previous offer that was announced but never bound is ours to
     * destroy, or it leaks. */
    if (pl->primsel_pending_mimes.offer &&
        (struct zwp_primary_selection_offer_v1 *)pl->primsel_pending_mimes.offer != offer)
        zwp_primary_selection_offer_v1_destroy(
            (struct zwp_primary_selection_offer_v1 *)pl->primsel_pending_mimes.offer);
    pl->primsel_pending_mimes = (struct wp_offer_mimes){.offer = (struct wl_data_offer *)offer};
    zwp_primary_selection_offer_v1_add_listener(offer, &primary_offer_listener, pl);
}
static void pdev_selection(void *data, struct zwp_primary_selection_device_v1 *dev,
                           struct zwp_primary_selection_offer_v1 *offer) {
    wp_platform *pl = data;
    (void)dev;
    if (pl->primsel_offer && pl->primsel_offer != offer)
        zwp_primary_selection_offer_v1_destroy(pl->primsel_offer);
    pl->primsel_offer = offer; /* may be NULL when the selection is cleared */
    pl->primsel_offer_mimes = (struct wp_offer_mimes){.offer = (struct wl_data_offer *)offer};
    if (offer &&
        (struct zwp_primary_selection_offer_v1 *)pl->primsel_pending_mimes.offer == offer) {
        pl->primsel_offer_mimes = pl->primsel_pending_mimes;
        pl->primsel_pending_mimes = (struct wp_offer_mimes){};
    }
}
static const struct zwp_primary_selection_device_v1_listener primary_device_listener = {
    .data_offer = pdev_data_offer,
    .selection = pdev_selection,
};

/* Our outgoing primary selection: serves the same buffer as the clipboard
 * source (wp_clip_set_text mirrors every copy onto both). */
static void psource_send(void *data, struct zwp_primary_selection_source_v1 *src, const char *mime,
                         int32_t fd) {
    wp_platform *pl = data;
    (void)src;
    (void)mime;
    portico_window_fd_open_record(fd, WINDOW_FD_PRIMARY_WRITE);
    const char *p = pl->copy_buf;
    size_t left = pl->copy_len;
    wp_transfer_write(pl, fd, WINDOW_FD_PRIMARY_WRITE, p, left);
}
static void psource_cancelled(void *data, struct zwp_primary_selection_source_v1 *src) {
    wp_platform *pl = data;
    zwp_primary_selection_source_v1_destroy(src);
    if (pl->primsel_source == src)
        pl->primsel_source = nullptr;
}
static const struct zwp_primary_selection_source_v1_listener primary_source_listener = {
    .send = psource_send,
    .cancelled = psource_cancelled,
};

void wp_maybe_create_primsel_device(wp_platform *pl) {
    if (pl->primsel_device || !pl->primsel_mgr || !pl->seat)
        return;
    pl->primsel_device =
        zwp_primary_selection_device_manager_v1_get_device(pl->primsel_mgr, pl->seat);
    if (pl->primsel_device)
        zwp_primary_selection_device_v1_add_listener(pl->primsel_device, &primary_device_listener,
                                                     pl);
}

/* Middle-click paste: request the primary selection's text and deliver it
 * through the same async paste channel as the clipboard (portico_ui_paste routes
 * it to the focused text widget, so a middle click anywhere pastes into
 * whatever holds focus — the standard desktop behaviour). */
void wp_primsel_paste(wp_platform *pl) {
    if (!pl->primsel_offer || !pl->ui)
        return;

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0)
        return;
    /* Text family only (no uri-list): utf-8 beats legacy text/plain; fall
     * back to utf-8 when the offer predates our MIME tracking. */
    const struct wp_offer_mimes *m = &pl->primsel_offer_mimes;
    const char *mime = ((struct zwp_primary_selection_offer_v1 *)m->offer == pl->primsel_offer &&
                        m->text_plain && !m->text_utf8)
                           ? "text/plain"
                           : "text/plain;charset=utf-8";
    portico_window_fd_open_record(fds[1], WINDOW_FD_PIPE_WRITE);
    portico_window_fd_open_record(fds[0], WINDOW_FD_PIPE_READ);
    zwp_primary_selection_offer_v1_receive(pl->primsel_offer, mime, fds[1]);
    portico_window_fd_close_record(fds[1], WINDOW_FD_PIPE_WRITE);
    wl_display_flush(pl->display);

    if (!wp_transfer_read(pl, fds[0], false, false))
        portico_window_fd_close_record(fds[0], WINDOW_FD_PIPE_READ);
}

/* portico_ui_clipboard.set_text — advertise `utf8` as the system selection, and
 * mirror it onto the primary selection (the X11-style middle-click
 * clipboard) so explicit copies are also middle-pasteable. */
void wp_clip_set_text(const char *utf8, size_t len, void *user) {
    wp_platform *pl = user;
    if (!pl->data_device_mgr || !pl->data_device || !utf8 || !len)
        return;

    char *copy = malloc(len);
    if (!copy)
        return;
    struct wl_data_source *source = wl_data_device_manager_create_data_source(pl->data_device_mgr);
    if (!source) {
        free(copy);
        return;
    }
    memcpy(copy, utf8, len);
    /* Old offers must never answer a pending request with new content. */
    if (pl->copy_source)
        wl_data_source_destroy(pl->copy_source);
    if (pl->primsel_source) {
        zwp_primary_selection_source_v1_destroy(pl->primsel_source);
        pl->primsel_source = nullptr;
    }
    free(pl->copy_buf);
    pl->copy_buf = copy;
    pl->copy_len = len;

    pl->copy_source = source;
    wl_data_source_add_listener(pl->copy_source, &data_source_listener, pl);

    bool is_gnome_files = (len >= 5 && strncmp(copy, "copy\n", 5) == 0) ||
                          (len >= 4 && strncmp(copy, "cut\n", 4) == 0);
    bool is_uri_list =
        (len >= 7 && (strncmp(copy, "file://", 7) == 0 || strncmp(copy, "http://", 7) == 0)) ||
        (len >= 8 && strncmp(copy, "https://", 8) == 0);
    if (is_gnome_files) {
        wl_data_source_offer(pl->copy_source, "x-special/gnome-copied-files");
        wl_data_source_offer(pl->copy_source, "text/uri-list");
    } else if (is_uri_list) {
        wl_data_source_offer(pl->copy_source, "text/uri-list");
    }
    wl_data_source_offer(pl->copy_source, "text/plain;charset=utf-8");
    wl_data_source_offer(pl->copy_source, "text/plain");
    wl_data_source_offer(pl->copy_source, "UTF8_STRING");
    wl_data_device_set_selection(pl->data_device, pl->copy_source, pl->last_serial);

    if (pl->primsel_mgr && pl->primsel_device) {
        pl->primsel_source = zwp_primary_selection_device_manager_v1_create_source(pl->primsel_mgr);
        if (!pl->primsel_source)
            return;
        zwp_primary_selection_source_v1_add_listener(pl->primsel_source, &primary_source_listener,
                                                     pl);
        zwp_primary_selection_source_v1_offer(pl->primsel_source, "text/plain;charset=utf-8");
        zwp_primary_selection_source_v1_offer(pl->primsel_source, "text/plain");
        zwp_primary_selection_device_v1_set_selection(pl->primsel_device, pl->primsel_source,
                                                      pl->last_serial);
    }
}

/* The window must keep dispatching events to answer its own paste. */
void wp_clip_request_text(void *user) {
    wp_platform *pl = user;
    if (!pl->selection_offer || !pl->ui)
        return;

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0)
        return;
    /* Negotiate against the offer's advertised types; fall back to the
     * UTF-8 type when the offer predates our MIME tracking (harmless: the
     * source simply refuses a type it does not have). */
    const struct wp_offer_mimes *m = &pl->selection_offer_mimes;
    const char *mime = offer_pick_mime(m);
    if (!mime)
        mime = "text/plain;charset=utf-8";
    portico_window_fd_open_record(fds[1], WINDOW_FD_PIPE_WRITE);
    portico_window_fd_open_record(fds[0], WINDOW_FD_PIPE_READ);
    wl_data_offer_receive(pl->selection_offer, mime, fds[1]);
    portico_window_fd_close_record(fds[1], WINDOW_FD_PIPE_WRITE);
    wl_display_flush(pl->display);

    if (!wp_transfer_read(pl, fds[0], false, false))
        portico_window_fd_close_record(fds[0], WINDOW_FD_PIPE_READ);
}

int wp_start_drag(const char *text, size_t len, uint32_t actions, void *user) {
    (void)user;
    portico_window_dnd_source src = {
        .actions = actions,
        .static_text = text,
        .static_text_len = len,
    };
    return portico_window_dnd_start(&src);
}

void wp_data_cleanup(wp_platform *pl) {
    /* Clipboard buffers we own (wp_clip_set_text mallocs copy_buf; the data
     * offer / source are normally released by the compositor, but free the
     * heap buffer and any still-live offer so teardown doesn't leak). A
     * drop read still in flight owns its offer via dnd_job_offer (the
     * reader has already been joined). */
    free(pl->copy_buf);
    if (pl->dnd_job_offer) {
        wl_data_offer_destroy(pl->dnd_job_offer);
        pl->dnd_job_offer = nullptr;
    }
    if (pl->copy_source)
        wl_data_source_destroy(pl->copy_source);
    drag_source_cleanup(pl);
    if (pl->selection_offer)
        wl_data_offer_destroy(pl->selection_offer);
    if (pl->dnd_offer && pl->dnd_offer != pl->selection_offer)
        wl_data_offer_destroy(pl->dnd_offer);
    if (pl->pending_offer_mimes.offer && pl->pending_offer_mimes.offer != pl->selection_offer &&
        pl->pending_offer_mimes.offer != pl->dnd_offer)
        wl_data_offer_destroy(pl->pending_offer_mimes.offer);

    /* Primary selection: our source (if still live), the current offer,
     * any unbound pending offer, the per-seat device, and the manager. */
    if (pl->primsel_source)
        zwp_primary_selection_source_v1_destroy(pl->primsel_source);
    if (pl->primsel_offer)
        zwp_primary_selection_offer_v1_destroy(pl->primsel_offer);
    if (pl->primsel_pending_mimes.offer)
        zwp_primary_selection_offer_v1_destroy(
            (struct zwp_primary_selection_offer_v1 *)pl->primsel_pending_mimes.offer);
    if (pl->primsel_device)
        zwp_primary_selection_device_v1_destroy(pl->primsel_device);
    if (pl->primsel_mgr)
        zwp_primary_selection_device_manager_v1_destroy(pl->primsel_mgr);
}
