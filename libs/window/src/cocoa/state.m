/* AppKit window control, scheduling and drag source. */
#include "cocoa/internal.h"

void portico_window_request_animation_frame_cocoa(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (pl)
        pl->animation_frame_requested = true;
}

void portico_window_schedule_wake_ms_cocoa(uint32_t delay_ms) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl)
        return;
    pl->wake_deadline_ns =
        portico_window_wake_merge(pl->wake_deadline_ns, portico_window_now_ns(), delay_ms);
}

void portico_window_set_frame_policy_cocoa(portico_window_frame_policy policy) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (pl)
        pl->frame_policy = policy;
}

bool portico_window_get_native_surface_cocoa(portico_window_surface *out) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->view || ![pl->view.layer isKindOfClass:[CAMetalLayer class]])
        return false;
    NSRect backing = [pl->view convertRectToBacking:[pl->view bounds]];
    *out = (portico_window_surface){
        .kind = PORTICO_WINDOW_SURFACE_COCOA,
        .window = (__bridge void *)pl->view.layer,
        .width = backing.size.width > 1.0 ? (uint32_t)backing.size.width : 1u,
        .height = backing.size.height > 1.0 ? (uint32_t)backing.size.height : 1u,
        .scale = pl->scale,
    };
    return true;
}

/* All portico_window_* APIs operate on cocoa_active_platform() — the platform the active
 * portico_window_run call owns. They are documented as thread-affine to
 * portico_window_run and a no-op when no app is active. */

PORTICO_WINDOW_API void portico_window_minimize(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (pl && pl->window)
        [pl->window miniaturize:nil];
}

PORTICO_WINDOW_API void portico_window_maximize(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (pl && pl->window && ![pl->window isZoomed])
        [pl->window zoom:nil];
}

PORTICO_WINDOW_API void portico_window_unmaximize(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (pl && pl->window && [pl->window isZoomed])
        [pl->window zoom:nil];
}

PORTICO_WINDOW_API void portico_window_fullscreen(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window)
        return;
    if (([pl->window styleMask] & NSWindowStyleMaskFullScreen) == 0)
        [pl->window toggleFullScreen:nil];
}

PORTICO_WINDOW_API void portico_window_unfullscreen(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window)
        return;
    if (([pl->window styleMask] & NSWindowStyleMaskFullScreen) != 0)
        [pl->window toggleFullScreen:nil];
}

PORTICO_WINDOW_API void portico_window_restore(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window)
        return;
    if ([pl->window isMiniaturized])
        [pl->window deminiaturize:nil];
    if (([pl->window styleMask] & NSWindowStyleMaskFullScreen) != 0)
        [pl->window toggleFullScreen:nil];
    if ([pl->window isZoomed])
        [pl->window zoom:nil];
}

PORTICO_WINDOW_API void portico_window_focus(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window)
        return;
    [NSApp activateIgnoringOtherApps:YES];
    [pl->window makeKeyAndOrderFront:nil];
}

PORTICO_WINDOW_API void portico_window_close(void) {
    if (portico_window_headless__active()) {
        portico_window_headless__close();
        return;
    }
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (pl)
        pl->running = false;
}

PORTICO_WINDOW_API portico_window_state portico_window_get_state(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window || portico_window_headless__active())
        return (portico_window_state){};
    return (portico_window_state){
        .decoration = PORTICO_WINDOW_DECORATION_NATIVE,
        .maximized = [pl->window isZoomed],
        .fullscreen = ([pl->window styleMask] & NSWindowStyleMaskFullScreen) != 0,
        .activated = [pl->window isKeyWindow],
        .can_minimize = true,
        .can_maximize = true,
    };
}

PORTICO_WINDOW_API void portico_window_start_move(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window)
        return;
    NSEvent *current_event = [NSApp currentEvent];
    if (current_event)
        [pl->window performWindowDragWithEvent:current_event];
}

PORTICO_WINDOW_API void portico_window_set_title(const char *title) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window || !title)
        return;
    NSString *ns = [NSString stringWithUTF8String:title];
    if (ns)
        [pl->window setTitle:ns];
}

PORTICO_WINDOW_API void portico_window_set_min_size(const portico_window_set_min_size_opts *opts) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window || !opts)
        return;
    pl->min_w = opts->width;
    pl->min_h = opts->height;
    /* {0,0} is AppKit's "no minimum" sentinel, matching the 0-clears
     * convention of window/window.h. */
    [pl->window setContentMinSize:NSMakeSize(opts->width > 0 ? opts->width : 0,
                                             opts->height > 0 ? opts->height : 0)];
}

PORTICO_WINDOW_API void portico_window_set_max_size(const portico_window_set_max_size_opts *opts) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->window || !opts)
        return;
    pl->max_w = opts->width;
    pl->max_h = opts->height;
    /* AppKit has no "no maximum" sentinel; FLT_MAX is the de-facto one. */
    [pl->window setContentMaxSize:NSMakeSize(opts->width > 0 ? opts->width : FLT_MAX,
                                             opts->height > 0 ? opts->height : FLT_MAX)];
}

PORTICO_WINDOW_API bool portico_window_get_geometry(int32_t *out_width, int32_t *out_height) {
    if (portico_window_headless__active())
        return portico_window_headless__get_geometry(out_width, out_height);
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl)
        return false;
    if (out_width)
        *out_width = pl->width;
    if (out_height)
        *out_height = pl->height;
    return true;
}

PORTICO_WINDOW_API int portico_window_dnd_start(const portico_window_dnd_source *source) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    if (!pl || !pl->view || pl->drag_active || !source || !portico_window_drag_has_text(source) ||
        !portico_window_drag_offer(cocoa_drag_actions, source->actions))
        return -1;
    NSEvent *event = [NSApp currentEvent];
    if (!event)
        return -1;
    NSPasteboardItem *item = [[NSPasteboardItem alloc] init];
    NSString *str = [[NSString alloc] initWithBytes:source->static_text
                                             length:source->static_text_len
                                           encoding:NSUTF8StringEncoding];
    if (!str || ![item setString:str forType:NSPasteboardTypeString])
        return -1;

    NSDraggingItem *dragItem = [[NSDraggingItem alloc] initWithPasteboardWriter:item];
    NSRect frame = NSMakeRect(0, 0, 32, 32);
    [dragItem setDraggingFrame:frame contents:[[NSImage alloc] initWithSize:NSMakeSize(16, 16)]];

    pl->drag_source =
        (portico_window_drag){.actions = source->actions, .callbacks = source->callbacks};
    pl->drag_active = true;
    if (![pl->view beginDraggingSessionWithItems:@[ dragItem ] event:event source:pl->view]) {
        pl->drag_active = false;
        pl->drag_source = (portico_window_drag){};
        return -1;
    }
    return 0;
}

PORTICO_WINDOW_API bool portico_window_dnd_is_active(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    return pl && (pl->drag_active || pl->drag_inside);
}

PORTICO_WINDOW_API void portico_window_dnd_cancel(void) {
    PorticoWindowPlatform *pl = cocoa_active_platform();
    /* AppKit owns the session until endedAtPoint. Withdraw our offer now. */
    if (pl && pl->drag_active)
        pl->drag_source.actions = 0;
}
