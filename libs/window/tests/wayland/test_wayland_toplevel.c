/* Private Wayland connection. Advertise an xdg_surface directly so no GPU,
 * display server or desktop session is needed to exercise the role protocol. */
#include "input/event_internal.h"
#include "optics_test.h"
#include "wayland/internal.h"
#include <sys/socket.h>
#include <wayland-server.h>

thread_local wp_platform *g_active_pl;
static struct wl_display *server;
static struct wl_resource *surface, *top, *decoration;
static struct wl_resource *seat, *pointer, *touch, *content;
static struct wl_resource *tablet_seat, *tool, *tablet;
static struct zwp_tablet_v2 *tablet_proxy;
static uint32_t ack, requested, move_serial, resize_serial, edge;
static unsigned resizes, acknowledgements, maximize_requests, unmaximize_requests;
static uint32_t menu_serial;
static int32_t menu_x, menu_y;
static portico_window_cursor frame_cursor;
static bool headless;

bool portico_window_headless__active(void) {
    return headless;
}
/* No cursor surfaces or selection managers in this private connection. */
void wp_cursor_focus(void *user, struct zwp_tablet_tool_v2 *tool, uint32_t serial, bool focused) {
    (void)serial;
    if (!tool && user)
        ((wp_platform *)user)->mouse.focused = focused;
}
void portico_window_cursor_frame(portico_window_cursor shape) {
    frame_cursor = shape;
}
void wp_cursor_set_locked(wp_platform *, bool) {}
void wp_cursor_reset(wp_cursor_target *) {}
void wp_maybe_create_data_device(wp_platform *) {}
void wp_maybe_create_primsel_device(wp_platform *) {}
void wp_primsel_paste(wp_platform *) {}

static bool consume_press;
static unsigned presses;
static portico_window_event_disposition observe(portico_window_event *ev, void *) {
    if (ev->type == PORTICO_WINDOW_EVENT_RESIZE) {
        OT_EXPECT(ev->resize.width == (uint32_t)g_active_pl->width &&
                  ev->resize.height == (uint32_t)g_active_pl->height);
        ++resizes;
    }
    if (ev->type == PORTICO_WINDOW_EVENT_POINTER_BUTTON && ev->button.pressed) {
        ++presses;
        if (consume_press) {
            /* The CSD host needs the grab before the press reaches the accumulator. */
            portico_window_start_move();
            portico_window_start_resize(PORTICO_WINDOW_RESIZE_TOP);
            return PORTICO_WINDOW_EVENT_DROP;
        }
    }
    return PORTICO_WINDOW_EVENT_PASS;
}

static void bind_object(struct wl_client *client, void *data, uint32_t version, uint32_t id);
static int dispatch(const void *impl, void *object, uint32_t opcode, const struct wl_message *msg,
                    union wl_argument *args) {
    (void)impl;
    (void)opcode;
    struct wl_resource *resource = object;
    struct wl_client *client = wl_resource_get_client(resource);
    if (!strcmp(msg->name, "get_toplevel"))
        bind_object(client, (void *)&xdg_toplevel_interface, wl_resource_get_version(resource),
                    args[0].n);
    else if (!strcmp(msg->name, "get_tablet_seat"))
        bind_object(client, (void *)&zwp_tablet_seat_v2_interface, 1, args[0].n);
    else if (!strcmp(msg->name, "get_touch"))
        bind_object(client, (void *)&wl_touch_interface, 1, args[0].n);
    else if (!strcmp(msg->name, "get_pointer"))
        bind_object(client, (void *)&wl_pointer_interface, 1, args[0].n);
    else if (!strcmp(msg->name, "get_toplevel_decoration"))
        bind_object(client, (void *)&zxdg_toplevel_decoration_v1_interface, 1, args[0].n);
    else if (!strcmp(msg->name, "set_mode"))
        requested = args[0].u;
    else if (!strcmp(msg->name, "ack_configure")) {
        ++acknowledgements;
        ack = args[0].u;
    } else if (!strcmp(msg->name, "move"))
        move_serial = args[1].u;
    else if (!strcmp(msg->name, "show_window_menu")) {
        menu_serial = args[1].u;
        menu_x = args[2].i;
        menu_y = args[3].i;
    } else if (!strcmp(msg->name, "resize")) {
        resize_serial = args[1].u;
        edge = args[2].u;
    } else if (!strcmp(msg->name, "set_maximized")) {
        ++maximize_requests;
    } else if (!strcmp(msg->name, "unset_maximized")) {
        ++unmaximize_requests;
    } else if (!strcmp(msg->name, "destroy"))
        wl_resource_destroy(resource);
    else
        OT_EXPECT(false);
    return 0;
}

static void bind_object(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    struct wl_resource *r = wl_resource_create(client, data, (int)version, id);
    OT_REQUIRE(r);
    wl_resource_set_dispatcher(r, dispatch, nullptr, nullptr, nullptr);
    if (data == &zwp_tablet_seat_v2_interface)
        tablet_seat = r;
    if (data == &zwp_tablet_tool_v2_interface)
        tool = r;
    if (data == &zwp_tablet_v2_interface)
        tablet = r;
    if (data == &wl_seat_interface)
        seat = r;
    if (data == &wl_touch_interface)
        touch = r;
    if (data == &wl_pointer_interface)
        pointer = r;
    if (data == &wl_surface_interface)
        content = r;
    if (data == &xdg_surface_interface)
        surface = r;
    if (data == &xdg_toplevel_interface)
        top = r;
    if (data == &zxdg_toplevel_decoration_v1_interface)
        decoration = r;
}

static void advertise(void *data, struct wl_registry *registry, uint32_t name, const char *iface,
                      uint32_t version) {
    wp_platform *pl = data;
    if (!strcmp(iface, "xdg_surface"))
        pl->xdg_surface = wl_registry_bind(registry, name, &xdg_surface_interface, version);
    if (!strcmp(iface, "wl_seat"))
        wp_bind_seat(pl, name, version);
    if (!strcmp(iface, "zwp_tablet_manager_v2"))
        wp_bind_tablet_manager(pl, name, version);
    if (!strcmp(iface, "zwp_tablet_v2"))
        tablet_proxy = wl_registry_bind(registry, name, &zwp_tablet_v2_interface, version);
    if (!strcmp(iface, "wl_surface"))
        pl->surface = wl_registry_bind(registry, name, &wl_surface_interface, version);
    if (!strcmp(iface, "zxdg_decoration_manager_v1"))
        pl->deco_mgr =
            wl_registry_bind(registry, name, &zxdg_decoration_manager_v1_interface, version);
}

static void removed(void *data, struct wl_registry *registry, uint32_t name) {
    (void)data;
    (void)registry;
    (void)name;
}

static void requests(void) {
    OT_REQUIRE(wl_display_flush(g_active_pl->display) >= 0);
    OT_REQUIRE(wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) == 0);
}

static void events(void) {
    wl_display_flush_clients(server);
    struct pollfd fd = {.fd = wl_display_get_fd(g_active_pl->display), .events = POLLIN};
    OT_REQUIRE(poll(&fd, 1, 1000) == 1);
    OT_REQUIRE(wl_display_dispatch(g_active_pl->display) >= 0);
}

static void exercise_devices(wp_platform *pl) {
    OT_REQUIRE(tablet_seat && tablet);
    bind_object(wl_resource_get_client(tablet_seat), (void *)&zwp_tablet_tool_v2_interface, 1, 0);
    wl_resource_post_event(tablet_seat, 1, tool);          /* tool_added */
    wl_resource_post_event(tool, 6, 60u, tablet, content); /* proximity_in */
    wl_touch_send_down(touch, 61, 0, content, 12, wl_fixed_from_int(5), wl_fixed_from_int(9));
    events();
    const unsigned before = presses;
    /* A pen must not enter a CSD callback with the finger's serial. */
    consume_press = true;
    move_serial = resize_serial = 0;
    wl_resource_post_event(tool, 10, wl_fixed_from_int(40), wl_fixed_from_int(50));
    wl_resource_post_event(tool, 8, 62u); /* tip down */
    wl_resource_post_event(tool, 9);      /* tip up */
    wl_pointer_send_motion(pointer, 0, wl_fixed_from_int(123), wl_fixed_from_int(456));
    events();
    requests();
    OT_EXPECT(presses == before && !move_serial && !resize_serial);
    OT_EXPECT(pl->acc.cx == 5 && pl->acc.cy == 9 && pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);
    consume_press = false;
    wl_touch_send_up(touch, 63, 0, 12);
    wl_pointer_send_button(pointer, 64, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_resource_post_event(tool, 10, wl_fixed_from_int(80), wl_fixed_from_int(90));
    wl_resource_post_event(tool, 8, 65u);
    wl_resource_post_event(tool, 9);
    events();
    OT_EXPECT(pl->acc.cx == 123 && pl->acc.cy == 456 && pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);
    portico_window_start_move();
    requests();
    OT_EXPECT(move_serial == 64 && pl->last_serial == 64);

    /* Pen-only clicks use the latest pen coordinates and never borrow the
     * mouse serial. A foreign press and release cannot end a pen stroke. */
    wl_pointer_send_button(pointer, 66, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    wl_resource_post_event(tool, 8, 67u);
    wl_pointer_send_leave(pointer, 68, content);
    wl_pointer_send_enter(pointer, 69, content, wl_fixed_from_int(345), wl_fixed_from_int(123));
    wl_pointer_send_button(pointer, 70, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 71, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    wl_touch_send_down(touch, 72, 0, content, 13, 0, 0);
    wl_touch_send_cancel(touch);
    events();
    move_serial = 0;
    portico_window_start_move();
    requests();
    OT_EXPECT(!move_serial && pl->acc.cx == 80 && pl->acc.cy == 90 &&
              pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);
    wl_resource_post_event(tool, 9);
    /* A barrel button held across proximity_out must not block the mouse. */
    wl_resource_post_event(tool, 17, 72u, BTN_STYLUS, ZWP_TABLET_TOOL_V2_BUTTON_STATE_PRESSED);
    events();
    OT_EXPECT(pl->acc.down[PORTICO_WINDOW_BUTTON_RIGHT]);
    wl_resource_post_event(tool, 7); /* proximity_out */
    wl_pointer_send_button(pointer, 73, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 74, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    events();
    OT_EXPECT(pl->acc.cx == 345 && pl->acc.cy == 123 && !pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT] &&
              !pl->acc.down[PORTICO_WINDOW_BUTTON_RIGHT]);
}

static void exercise_grabs(wp_platform *pl) {
    const uint32_t both = WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_TOUCH;
    wl_seat_send_capabilities(seat, both);
    events();
    requests();
    OT_REQUIRE(pointer && touch && content);
    consume_press = true;
    wl_pointer_send_enter(pointer, 30, content, 0, 0);
    wl_touch_send_down(touch, 31, 0, content, 7, 0, 0);
    events();
    requests();
    OT_EXPECT(move_serial == 31 && resize_serial == 31 && presses == 1);
    OT_EXPECT(!pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);

    /* A consumed press still owns the native grab. Other contacts, a
     * pointer press and even pointer removal must leave its serial intact. */
    wl_touch_send_down(touch, 32, 0, content, 8, 0, 0);
    wl_touch_send_up(touch, 33, 0, 8);
    wl_pointer_send_button(pointer, 34, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 35, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    wl_pointer_send_leave(pointer, 36, content);
    wl_seat_send_capabilities(seat, WL_SEAT_CAPABILITY_TOUCH);
    events();
    move_serial = 0;
    portico_window_start_move();
    requests();
    OT_EXPECT(move_serial == 31 && presses == 1);
    wl_touch_send_up(touch, 37, 0, 7);
    wl_seat_send_capabilities(seat, both);
    events();
    move_serial = 0;
    portico_window_start_move();
    requests();
    OT_EXPECT(!move_serial && !pl->acc.released[PORTICO_WINDOW_BUTTON_LEFT]);

    /* The converse case protects an ordinary mouse drag from touch cancel. */
    consume_press = false;
    wl_pointer_send_enter(pointer, 38, content, 0, 0);
    wl_pointer_send_button(pointer, 39, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_touch_send_down(touch, 40, 0, content, 9, 0, 0);
    wl_touch_send_cancel(touch);
    events();
    portico_window_start_move();
    requests();
    OT_EXPECT(move_serial == 39 && pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);
    wl_pointer_send_button(pointer, 41, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    events();
    OT_EXPECT(!pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);

    /* An unconsumed tap still reaches the UI. The pointer cannot redirect
     * the touch release or open its context menu at the finger's position. */
    pl->acc = (portico_window_accum){};
    wl_touch_send_down(touch, 42, 0, content, 10, 0, 0);
    wl_touch_send_motion(touch, 0, 10, wl_fixed_from_int(7), wl_fixed_from_int(13));
    wl_pointer_send_motion(pointer, 0, 0, 0);
    wl_pointer_send_button(pointer, 43, 0, BTN_RIGHT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_touch_send_up(touch, 44, 0, 10);
    events();
    OT_EXPECT(pl->acc.pressed[PORTICO_WINDOW_BUTTON_LEFT] &&
              pl->acc.released[PORTICO_WINDOW_BUTTON_LEFT] &&
              !pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);
    OT_EXPECT(pl->acc.cx == 7 && pl->acc.cy == 13 && !pl->acc.down[PORTICO_WINDOW_BUTTON_RIGHT]);

    exercise_devices(pl);
    for (int loss = 0; loss < 2; ++loss) {
        pl->acc = (portico_window_accum){};
        wl_touch_send_down(touch, 45 + loss, 0, content, 11, 0, 0);
        events();
        OT_EXPECT(pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT]);
        if (loss)
            wl_seat_send_capabilities(seat, WL_SEAT_CAPABILITY_POINTER);
        else
            wl_touch_send_cancel(touch);
        events();
        resize_serial = 0;
        portico_window_start_resize(PORTICO_WINDOW_RESIZE_LEFT);
        requests();
        OT_EXPECT(!resize_serial && !pl->acc.down[PORTICO_WINDOW_BUTTON_LEFT] &&
                  !pl->acc.pressed[PORTICO_WINDOW_BUTTON_LEFT]);
    }

    /* Declarative Wayland CSD caption regions (ADR-0007): resize cursors,
     * interactive resize/move, double-click maximize, right-click window menu,
     * pass-through on maximize/client rects, and clean opt-out via nullptr. */
    const portico_window_rect drag[] = {{20.0f, 0.0f, 400.0f, 40.0f}};
    portico_window_set_caption_regions(&(portico_window_set_caption_regions_opts){
        .drag = drag,
        .drag_count = 1,
        .maximize = {440.0f, 8.0f, 32.0f, 24.0f},
        .resize_border = 8.0f,
    });
    pl->acc = (portico_window_accum){};
    frame_cursor = PORTICO_WINDOW_CURSOR_DEFAULT;
    move_serial = resize_serial = edge = menu_serial = 0;
    maximize_requests = unmaximize_requests = 0;
    unsigned before_presses = presses;

    /* Corner hover sets diagonal resize cursor; interior clears it. */
    wl_pointer_send_enter(pointer, 80, content, wl_fixed_from_int(2), wl_fixed_from_int(2));
    events();
    OT_EXPECT(frame_cursor == PORTICO_WINDOW_CURSOR_RESIZE_NWSE);

    /* Primary click on resize edge triggers xdg_toplevel.resize and is consumed. */
    wl_pointer_send_button(pointer, 81, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 82, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    events();
    requests();
    OT_EXPECT(resize_serial == 81 && edge == XDG_TOPLEVEL_RESIZE_EDGE_TOP_LEFT);
    OT_EXPECT(presses == before_presses && !pl->acc.pressed[PORTICO_WINDOW_BUTTON_LEFT] &&
              !pl->acc.released[PORTICO_WINDOW_BUTTON_LEFT]);

    /* Move onto drag strip: cursor returns to DEFAULT; single click moves;
     * second click within double-click window maximizes. */
    wl_pointer_send_motion(pointer, 0, wl_fixed_from_int(100), wl_fixed_from_int(20));
    events();
    OT_EXPECT(frame_cursor == PORTICO_WINDOW_CURSOR_DEFAULT);
    wl_pointer_send_button(pointer, 83, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 84, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    events();
    requests();
    OT_EXPECT(move_serial == 83 && maximize_requests == 0 && presses == before_presses);
    wl_pointer_send_button(pointer, 85, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 86, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    events();
    requests();
    OT_EXPECT(maximize_requests == 1 && presses == before_presses &&
              !pl->acc.pressed[PORTICO_WINDOW_BUTTON_LEFT] &&
              !pl->acc.released[PORTICO_WINDOW_BUTTON_LEFT]);

    /* Secondary click on drag strip opens window menu and is consumed. */
    wl_pointer_send_button(pointer, 87, 0, BTN_RIGHT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 88, 0, BTN_RIGHT, WL_POINTER_BUTTON_STATE_RELEASED);
    events();
    requests();
    OT_EXPECT(menu_serial == 87 && menu_x == 100 && menu_y == 20 &&
              !pl->acc.pressed[PORTICO_WINDOW_BUTTON_RIGHT]);

    /* Click on maximize button passes through to UI on Wayland (client owns it). */
    wl_pointer_send_motion(pointer, 0, wl_fixed_from_int(450), wl_fixed_from_int(16));
    wl_pointer_send_button(pointer, 89, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    wl_pointer_send_button(pointer, 90, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
    events();
    OT_EXPECT(presses == before_presses + 1 && pl->acc.pressed[PORTICO_WINDOW_BUTTON_LEFT]);

    /* Pointer leave clears edge resize cursor; nullptr opts out completely. */
    wl_pointer_send_motion(pointer, 0, wl_fixed_from_int(638), wl_fixed_from_int(100));
    events();
    OT_EXPECT(frame_cursor == PORTICO_WINDOW_CURSOR_RESIZE_EW);
    wl_pointer_send_leave(pointer, 91, content);
    events();
    OT_EXPECT(frame_cursor == PORTICO_WINDOW_CURSOR_DEFAULT);
    portico_window_set_caption_regions(nullptr);
    OT_EXPECT(!pl->caption_managed);
}

static void configure(uint32_t serial) {
    unsigned before = acknowledgements;
    wl_resource_post_event(surface, 0, serial);
    events();
    requests();
    OT_EXPECT(acknowledgements == before);
    if (g_active_pl->state.decoration == PORTICO_WINDOW_DECORATION_NONE)
        return;
    OT_EXPECT(g_active_pl->configure_needs_paint && g_active_pl->configure_needs_build);
    OT_EXPECT(!g_active_pl->animation_frame_requested);
    g_active_pl->configure_needs_paint = false;
    g_active_pl->configure_needs_build = false;
    OT_EXPECT(g_active_pl->configure.serial == serial);
    wp_ack_frame(g_active_pl, g_active_pl->configure);
    wp_ack_frame(g_active_pl, g_active_pl->configure); /* retry of the same frame */
    requests();
    OT_EXPECT(ack == serial && acknowledgements == before + 1);
    g_active_pl->ack_pending_commit = false;
    g_active_pl->has_geometry_committed = true;
}

/* Same-size, same-mode state or hint change: wake build without forcing a
 * paint or polluting host_animating, and defer ack until build decides
 * whether to paint (`paint_frame == true`) or keep the current buffer. */
static void configure_state_change(uint32_t serial, bool paint_frame) {
    unsigned before = acknowledgements;
    wl_resource_post_event(surface, 0, serial);
    events();
    requests();
    OT_EXPECT(acknowledgements == before);
    OT_EXPECT(!g_active_pl->configure_needs_paint && g_active_pl->configure_needs_build);
    OT_EXPECT(!g_active_pl->animation_frame_requested);
    g_active_pl->configure_needs_build = false;
    OT_EXPECT(g_active_pl->configure.serial == serial);
    if (paint_frame) {
        wp_ack_frame(g_active_pl, g_active_pl->configure);
        requests();
        OT_EXPECT(ack == serial && acknowledgements == before + 1);
        g_active_pl->ack_pending_commit = false;
        g_active_pl->has_geometry_committed = true;
    } else {
        OT_EXPECT(wp_ack_compatible_locked(g_active_pl, g_active_pl->configure));
        OT_EXPECT(!wp_ack_compatible_locked(g_active_pl, g_active_pl->configure));
        requests();
        OT_EXPECT(ack == serial && acknowledgements == before + 1);
        OT_EXPECT(!g_active_pl->ack_pending_commit);
    }
}

/* No simulated presentation. A parked surface must respond on its own. */
static void configure_idle(uint32_t serial, bool expect_build) {
    unsigned before = acknowledgements;
    wl_resource_post_event(surface, 0, serial);
    events();
    requests();
    OT_EXPECT(ack == serial && acknowledgements == before + 1);
    OT_EXPECT(!g_active_pl->configure_needs_paint && !g_active_pl->ack_pending_commit);
    OT_EXPECT(g_active_pl->configure_needs_build == expect_build);
    OT_EXPECT(!g_active_pl->animation_frame_requested);
    g_active_pl->configure_needs_build = false;
}

static void exercise(bool manager, bool client_side_decorations) {
    const bool negotiate = manager && !client_side_decorations;
    top = surface = decoration = nullptr;
    ack = requested = move_serial = resize_serial = edge = 0;
    int pair[2];
    OT_REQUIRE(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) == 0);
    server = wl_display_create();
    OT_REQUIRE(server);
    OT_REQUIRE(wl_global_create(
        server, &xdg_surface_interface,
        manager ? (client_side_decorations ? xdg_surface_interface.version : 5) : 1,
        (void *)&xdg_surface_interface, bind_object));
    OT_REQUIRE(
        wl_global_create(server, &wl_seat_interface, 1, (void *)&wl_seat_interface, bind_object));
    OT_REQUIRE(wl_global_create(server, &wl_surface_interface, 1, (void *)&wl_surface_interface,
                                bind_object));
    if (!manager && !client_side_decorations) {
        OT_REQUIRE(wl_global_create(server, &zwp_tablet_manager_v2_interface, 1,
                                    (void *)&zwp_tablet_manager_v2_interface, bind_object));
        OT_REQUIRE(wl_global_create(server, &zwp_tablet_v2_interface, 1,
                                    (void *)&zwp_tablet_v2_interface, bind_object));
    }
    if (manager)
        OT_REQUIRE(wl_global_create(server, &zxdg_decoration_manager_v1_interface, 1,
                                    (void *)&zxdg_decoration_manager_v1_interface, bind_object));
    OT_REQUIRE(wl_client_create(server, pair[0]));
    wp_platform pl = {.display = wl_display_connect_to_fd(pair[1]), .width = 640, .height = 480};
    OT_REQUIRE(pl.display);
    g_active_pl = &pl;
    pl.registry = wl_display_get_registry(pl.display);
    const struct wl_registry_listener listener = {.global = advertise, .global_remove = removed};
    wl_registry_add_listener(pl.registry, &listener, &pl);
    requests();
    events();
    OT_REQUIRE(wp_toplevel_init(&pl, client_side_decorations));
    requests();
    OT_REQUIRE(top && surface);
    struct wl_array empty = {};
    if (manager) {
        pl.width = 1380;
        pl.height = 860;
        wl_resource_post_event(top, 2, 640, 480);
    }
    wl_resource_post_event(top, 0, 0, 0, &empty);
    if (negotiate) {
        /* An early surface event cannot grant permission to attach a buffer
         * while the initial decoration configure is still outstanding. */
        configure(10);
        OT_EXPECT(portico_window_get_state().decoration == PORTICO_WINDOW_DECORATION_NONE);
        OT_EXPECT(pl.width == 1380 && pl.height == 860);
        OT_REQUIRE(decoration && requested == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
        wl_resource_post_event(decoration, 0, ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
    } else {
        OT_EXPECT(!decoration && !pl.deco && !requested);
    }
    if (manager) {
        uint32_t cap = XDG_TOPLEVEL_WM_CAPABILITIES_MAXIMIZE;
        struct wl_array caps = {.size = sizeof cap, .data = &cap};
        wl_resource_post_event(top, 3, &caps);
    }
    events();
    OT_EXPECT(portico_window_get_state().decoration == PORTICO_WINDOW_DECORATION_NONE);
    OT_EXPECT(pl.width == (manager ? 1380 : 640));
    configure(11);
    OT_EXPECT(pl.width == 640 && pl.height == 480);
    portico_window_state s = portico_window_get_state();
    OT_EXPECT(s.decoration == PORTICO_WINDOW_DECORATION_CLIENT);
    OT_EXPECT(s.can_maximize && s.can_minimize == !manager);
    OT_EXPECT(pl.hints.can_fullscreen == !manager && pl.hints.can_show_window_menu == !manager);
    headless = true;
    OT_EXPECT(portico_window_get_state().decoration == PORTICO_WINDOW_DECORATION_NONE);
    headless = false;
    if (!manager && !client_side_decorations)
        exercise_grabs(&pl);
    pl.last_serial = 90;
    pl.press_serial = 37;
    pl.held_by[PORTICO_WINDOW_BUTTON_LEFT] = WP_SOURCE_POINTER;
    portico_window_start_move();
    portico_window_start_resize(PORTICO_WINDOW_RESIZE_BOTTOM_LEFT);
    requests();
    OT_EXPECT(move_serial == 37 && resize_serial == 37 &&
              edge == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT);
    portico_window_start_resize((portico_window_resize_edge)3);
    portico_window_start_resize((portico_window_resize_edge)UINT32_MAX);
    pl.held_by[PORTICO_WINDOW_BUTTON_LEFT] = WP_SOURCE_NONE;
    portico_window_start_resize(PORTICO_WINDOW_RESIZE_TOP);
    requests();
    OT_EXPECT(edge == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT);

    resizes = 0;
    static wp_pace_trace trace;
    trace.count = 0;
    pl.pace_trace = &trace;
    uint32_t values[] = {XDG_TOPLEVEL_STATE_MAXIMIZED, XDG_TOPLEVEL_STATE_ACTIVATED};
    struct wl_array states = {.size = sizeof values, .data = values};
    wl_resource_post_event(top, 0, 1600, 960, &states);
    events();
    OT_EXPECT(!portico_window_get_state().maximized && pl.width == 640);
    configure(12);
    pl.held_by[PORTICO_WINDOW_BUTTON_LEFT] = WP_SOURCE_POINTER;
    OT_EXPECT(pl.state.maximized && pl.state.activated && pl.width == 1600);
    portico_window_start_resize(PORTICO_WINDOW_RESIZE_RIGHT);
    requests();
    OT_EXPECT(edge == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT);
    values[0] = XDG_TOPLEVEL_STATE_FULLSCREEN;
    wl_resource_post_event(top, 0, 1600, 1080, &states);
    configure(13);
    OT_EXPECT(pl.state.fullscreen && !pl.state.maximized);
    portico_window_start_resize(PORTICO_WINDOW_RESIZE_TOP);
    requests();
    OT_EXPECT(edge == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT);
    wl_resource_post_event(top, 0, 0, 0, &empty);
    configure(14);
    OT_EXPECT(pl.width == 640 && pl.height == 480 && resizes == 3);
    OT_EXPECT(trace.count == 3 && trace.samples[2].event == WP_PACE_TRACE_RESIZE);
    OT_EXPECT(trace.samples[2].resize.generation == pl.configure.generation);
    OT_EXPECT(trace.samples[2].resize.width == 640 && trace.samples[2].resize.height == 480);
    OT_EXPECT(trace.samples[2].now_ns >= trace.samples[0].now_ns && trace.samples[0].now_ns > 0);
    OT_EXPECT(!pl.state.fullscreen && !pl.state.activated);
    if (negotiate) {
        pl.animation_frame_requested = false;
        wl_resource_post_event(decoration, 0, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
        events();
        OT_EXPECT(pl.state.decoration == PORTICO_WINDOW_DECORATION_CLIENT);
        configure(15);
        OT_EXPECT(pl.state.decoration == PORTICO_WINDOW_DECORATION_NATIVE);
        OT_EXPECT(!pl.animation_frame_requested && resizes == 3);
        portico_window_start_resize(PORTICO_WINDOW_RESIZE_LEFT);
        requests();
        OT_EXPECT(edge == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT);
    }
    /* Same-size activation changes (e.g. initial map focus or Alt+Tab) must
     * wake build without forcing a GPU paint or polluting host_animating, and
     * allow a bufferless ack when build reports no visual change. */
    {
        uint32_t active_flag = XDG_TOPLEVEL_STATE_ACTIVATED;
        struct wl_array active_only = {.size = sizeof active_flag, .data = &active_flag};
        wl_resource_post_event(top, 0, 640, 480, &active_only);
        configure_state_change(100, /*paint_frame=*/false);
        OT_EXPECT(pl.state.activated && resizes == 3);

        /* A follow-up identical configure arriving before build runs must not
         * bypass the pending build and ack early. */
        unsigned before_batch = acknowledgements;
        wl_resource_post_event(top, 0, 640, 480, &empty);
        wl_resource_post_event(surface, 0, 101);
        wl_resource_post_event(top, 0, 640, 480, &empty);
        wl_resource_post_event(surface, 0, 102);
        events();
        requests();
        OT_EXPECT(acknowledgements == before_batch);
        OT_EXPECT(!pl.configure_needs_paint && pl.configure_needs_build && !pl.state.activated);
        pl.configure_needs_build = false;
        OT_EXPECT(wp_ack_compatible_locked(&pl, pl.configure));
        requests();
        OT_EXPECT(ack == 102 && acknowledgements == before_batch + 1);
    }
    if (manager) {
        pl.animation_frame_requested = false;
        wl_resource_post_event(top, 3, &empty);
        events();
        OT_EXPECT(portico_window_get_state().can_maximize && !pl.configure_needs_build);
        configure_state_change(16, /*paint_frame=*/true);
        OT_EXPECT(!pl.state.can_maximize && !pl.state.can_minimize);
        OT_EXPECT(!pl.animation_frame_requested && resizes == 3);
        wl_resource_post_event(top, 3, &empty);
        configure_idle(17, /*expect_build=*/false);
        OT_EXPECT(!pl.animation_frame_requested && resizes == 3);
    }
    /* Only the last size in the batch applies. Each axis is independent. */
    wl_resource_post_event(top, 0, 720, 520, &empty);
    wl_resource_post_event(top, 0, 810, 610, &empty);
    configure(18);
    OT_EXPECT(pl.width == 810 && pl.height == 610 && resizes == 4);
    wl_resource_post_event(top, 0, 1600, 1080, &states);
    configure(19);
    values[0] = XDG_TOPLEVEL_STATE_MAXIMIZED;
    wl_resource_post_event(top, 0, 1600, 960, &states);
    configure(20);
    wl_resource_post_event(top, 0, 0, 620, &empty);
    configure(21);
    OT_EXPECT(pl.width == 810 && pl.height == 620 && resizes == 7);
    if (manager && client_side_decorations) {
        pl.menu_press = true;
        pl.menu_serial = 89;
        OT_EXPECT(!portico_window_show_window_menu(4, 5));
        uint32_t advertised[] = {XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN,
                                 XDG_TOPLEVEL_WM_CAPABILITIES_WINDOW_MENU};
        struct wl_array caps = {.size = sizeof advertised, .data = advertised};
        wl_resource_post_event(top, 3, &caps);
        events();
        OT_EXPECT(!portico_window_get_frame_hints().can_fullscreen);
        configure_state_change(22, /*paint_frame=*/false);
        OT_EXPECT(portico_window_get_frame_hints().can_fullscreen);
        OT_EXPECT(portico_window_show_window_menu(102, 17));
        OT_EXPECT(!portico_window_show_window_menu(2, 3));
        requests();
        OT_EXPECT(menu_serial == 89 && menu_x == 102 && menu_y == 17);
#ifdef XDG_TOPLEVEL_STATE_CONSTRAINED_LEFT_SINCE_VERSION
        uint32_t flags[] = {XDG_TOPLEVEL_STATE_TILED_RIGHT, XDG_TOPLEVEL_STATE_CONSTRAINED_LEFT,
                            XDG_TOPLEVEL_STATE_SUSPENDED};
        struct wl_array tiled = {.size = sizeof flags, .data = flags};
        pl.animation_frame_requested = false;
        wl_resource_post_event(top, 0, 1024, 768, &tiled);
        events();
        OT_EXPECT(!pl.hints.suspended);
        configure(23);
        OT_EXPECT(pl.hints.suspended && !pl.animation_frame_requested);
        OT_EXPECT(pl.hints.tiled == PORTICO_WINDOW_RESIZE_RIGHT);
        OT_EXPECT(pl.hints.constrained == PORTICO_WINDOW_RESIZE_LEFT);
        portico_window_start_resize(PORTICO_WINDOW_RESIZE_RIGHT);
        portico_window_start_resize(PORTICO_WINDOW_RESIZE_TOP_LEFT);
        requests();
        OT_EXPECT(edge == XDG_TOPLEVEL_RESIZE_EDGE_RIGHT);
        pl.animation_frame_requested = false;
        tiled.size -= sizeof(uint32_t);
        wl_resource_post_event(top, 0, 1024, 768, &tiled);
        configure(24);
        OT_EXPECT(!pl.hints.suspended && !pl.animation_frame_requested);
        wl_resource_post_event(top, 0, 0, 0, &empty);
        configure(25);
        OT_EXPECT(!pl.hints.tiled && !pl.hints.constrained && pl.hints.can_show_window_menu);
        OT_EXPECT(pl.width == 810 && pl.height == 620);
#endif
#ifdef XDG_TOPLEVEL_STATE_SUSPENDED_SINCE_VERSION
        uint32_t hidden = XDG_TOPLEVEL_STATE_SUSPENDED;
        struct wl_array suspended = {.size = sizeof hidden, .data = &hidden};
        wl_resource_post_event(top, 0, 0, 0, &suspended);
        configure_idle(26, /*expect_build=*/true);
        OT_EXPECT(pl.hints.suspended);
        wl_resource_post_event(top, 0, 0, 0, &empty);
        configure(27); /* full paint on resume, even with no resize */
        OT_EXPECT(!pl.hints.suspended);
#endif
    }
    /* Skip obsolete queued sizes. An already acquired frame can still
     * finish before we acknowledge its successor. A serial may wrap to 0. */
    unsigned before = acknowledgements;
    wl_resource_post_event(top, 0, 700, 500, &empty);
    wl_resource_post_event(surface, 0, UINT32_MAX);
    events();
    const portico_window_frame_configure in_flight = pl.configure;
    OT_EXPECT(!wp_frame_obsolete(&pl, in_flight));
    wl_resource_post_event(top, 0, 800, 600, &empty);
    wl_resource_post_event(surface, 0, 0u);
    events();
    requests();
    OT_EXPECT(acknowledgements == before);
    OT_EXPECT(wp_frame_obsolete(&pl, in_flight));
    OT_EXPECT(!wp_frame_obsolete(&pl, pl.configure));
    /* A bufferless ack cannot overtake an uncommitted resize configure. */
    OT_EXPECT(!wp_ack_compatible_locked(&pl, pl.configure));
    wp_ack_frame(&pl, in_flight);
    requests();
    OT_EXPECT(ack == UINT32_MAX && acknowledgements == before + 1);
    wp_ack_frame(&pl, pl.configure);
    wp_ack_frame(&pl, in_flight);
    requests();
    OT_EXPECT(ack == 0 && acknowledgements == before + 2);
    /* If WSI failed after sending the ack, even an identical configure
     * cannot reuse the previous buffer until a real present succeeds. */
    OT_EXPECT(pl.ack_pending_commit);
    pl.configure_needs_paint = false;
    pl.configure_needs_build = false;
    wl_resource_post_event(top, 0, 800, 600, &empty);
    configure(1);
    wl_resource_post_event(top, 0, 800, 600, &empty);
    configure_idle(2, /*expect_build=*/false);
    wp_toplevel_destroy(&pl);
    if (pl.deco_mgr)
        zxdg_decoration_manager_v1_destroy(pl.deco_mgr);
    wp_seat_removed(&pl);
    portico_window_wayland__tablet_reset();
    if (tablet_proxy) {
        zwp_tablet_v2_destroy(tablet_proxy);
        tablet_proxy = nullptr;
    }
    wl_surface_destroy(pl.surface);
    wl_registry_destroy(pl.registry);
    requests();
    wl_display_disconnect(pl.display);
    wl_display_destroy_clients(server);
    wl_display_destroy(server);
    g_active_pl = nullptr;
}

int main(void) {
    portico_window__event_seam_configure(observe, nullptr);
    exercise(false, false);
    exercise(false, true);
    exercise(true, false);
    exercise(true, true);
    portico_window__event_seam_clear();
    return OT_REPORT();
}
