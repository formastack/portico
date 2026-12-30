/* Run the text-input-v3 client against a private compositor connection. */
#include "optics_test.h"
#include "wayland/internal.h"
#include <sys/socket.h>
#include <wayland-server.h>

static struct wl_resource *input, *surface;
static unsigned enables, disables, commits, reports, rectangles, batches;

static char surrounding[4001];
static int32_t cursor, anchor;

static void bind_object(struct wl_client *client, void *data, uint32_t version, uint32_t id);

static int request(const void *impl, void *object, uint32_t opcode, const struct wl_message *msg,
                   union wl_argument *args) {
    (void)impl;
    (void)opcode;
    struct wl_resource *resource = object;
    if (!strcmp(msg->name, "get_text_input")) {
        bind_object(wl_resource_get_client(resource), (void *)&zwp_text_input_v3_interface, 1,
                    args[0].n);
    } else if (!strcmp(msg->name, "enable")) {
        ++enables;
    } else if (!strcmp(msg->name, "disable")) {
        ++disables;
    } else if (!strcmp(msg->name, "commit")) {
        ++commits;
    } else if (!strcmp(msg->name, "set_surrounding_text")) {
        ++reports;
        OT_REQUIRE(strlen(args[0].s) < sizeof surrounding);
        strcpy(surrounding, args[0].s);
        cursor = args[1].i;
        anchor = args[2].i;
    } else if (!strcmp(msg->name, "set_cursor_rectangle")) {
        ++rectangles;
        OT_EXPECT(args[0].i == 8 && args[1].i == 9 && args[2].i == 1 && args[3].i == 20);
    } else if (!strcmp(msg->name, "destroy")) {
        if (resource == input)
            input = nullptr;
        wl_resource_destroy(resource);
    } else {
        OT_EXPECT(!strcmp(msg->name, "set_content_type"));
    }
    return 0;
}

static void bind_object(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    struct wl_resource *r = wl_resource_create(client, data, (int)version, id);
    OT_REQUIRE(r);
    wl_resource_set_dispatcher(r, request, nullptr, nullptr, nullptr);
    if (data == &wl_surface_interface)
        surface = r;
    if (data == &zwp_text_input_v3_interface)
        input = r;
}

static void advertise(void *data, struct wl_registry *registry, uint32_t name, const char *iface,
                      uint32_t version) {
    wp_platform *pl = data;
    if (!strcmp(iface, "zwp_text_input_manager_v3"))
        pl->ime.manager =
            wl_registry_bind(registry, name, &zwp_text_input_manager_v3_interface, version);
    if (!strcmp(iface, "wl_seat"))
        pl->seat = wl_registry_bind(registry, name, &wl_seat_interface, version);
    if (!strcmp(iface, "wl_surface"))
        pl->surface = wl_registry_bind(registry, name, &wl_surface_interface, version);
}

static void removed(void *data, struct wl_registry *registry, uint32_t name) {
    (void)data;
    (void)registry;
    (void)name;
}

static void requests(struct wl_display *server, const wp_platform *pl) {
    OT_REQUIRE(wl_display_flush(pl->display) >= 0);
    OT_REQUIRE(wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) == 0);
}

static void events(struct wl_display *server, const wp_platform *pl) {
    wl_display_flush_clients(server);
    struct pollfd fd = {.fd = wl_display_get_fd(pl->display), .events = POLLIN};
    OT_REQUIRE(poll(&fd, 1, 1000) == 1);
    OT_REQUIRE(wl_display_dispatch(pl->display) >= 0);
}

static portico_window_event_disposition observe(portico_window_event *ev, void *user) {
    (void)user;
    static const portico_window_event_type order[] = {PORTICO_WINDOW_EVENT_IME_DELETE,
                                                      PORTICO_WINDOW_EVENT_TEXT_COMMIT,
                                                      PORTICO_WINDOW_EVENT_PREEDIT};
    OT_REQUIRE(batches < 3);
    OT_EXPECT(ev->type == order[batches]);
    ++batches;
    return PORTICO_WINDOW_EVENT_PASS;
}

static void update(struct wl_display *server, wp_platform *pl) {
    wp_ime_update(pl);
    requests(server, pl);
}

static void check_fields(struct wl_display *server, wp_platform *pl) {
    portico_window_text_context *ctx = &pl->ui_frame.text;
    const unsigned first = commits;
    const unsigned old_reports = reports;
    ctx->selection_anchor = 0;
    update(server, pl);
    OT_EXPECT(reports == old_reports + 1 && cursor == 2 && anchor == 0);
    OT_EXPECT(enables == 1 && disables == 0 && commits == first + 1);

    /* A delayed batch from the same editor still applies, but a deletion
     * must not appear in a frame before the batch's done. */
    wl_resource_post_event(input, 4, 1u, 0u);
    events(server, pl);
    portico_window_input in = {};
    wp_ime_drain(pl, &in);
    OT_EXPECT(!in.ime_delete_before);
    wl_resource_post_event(input, 5, first);
    events(server, pl);
    wp_ime_drain(pl, &in);
    OT_EXPECT(in.ime_delete_before == 1 && in.ime_field_id == ctx->field_id);
    OT_EXPECT(!pl->acc.preedit[0]);

    wl_resource_post_event(input, 2, "ni", 2, 2);
    wl_resource_post_event(input, 5, commits);
    events(server, pl);
    OT_EXPECT(!strcmp(pl->acc.preedit, "ni"));
    const unsigned old_serial = commits;
    ctx->field_id++;
    update(server, pl);
    OT_EXPECT(!pl->acc.preedit[0]);
    OT_EXPECT(enables == 2 && disables == 1 && commits == old_serial + 2);
    OT_EXPECT(reports == old_reports + 2 && rectangles == 2);
    wl_resource_post_event(input, 3, "old");
    wl_resource_post_event(input, 5, old_serial);
    events(server, pl);
    portico_window_input_drain(&pl->acc, &in, (portico_window_point){}, 0);
    wp_ime_drain(pl, &in);
    OT_EXPECT(!in.text_utf8[0] && !in.ime_delete_before);
    wl_resource_post_event(input, 3, "new");
    wl_resource_post_event(input, 5, commits);
    events(server, pl);
    portico_window_input_drain(&pl->acc, &in, (portico_window_point){}, 0);
    wp_ime_drain(pl, &in);
    OT_EXPECT(!strcmp(in.text_utf8, "new") && in.ime_field_id == ctx->field_id);
}

static void check_limits(struct wl_display *server, wp_platform *pl) {
    /* Non-NUL-terminated borrowed slice. Both cuts fall inside a scalar. */
    char large[5400];
    for (size_t i = 0; i < sizeof large; i += 3)
        memcpy(large + i, "中", 3);
    portico_window_text_context *ctx = &pl->ui_frame.text;
    ctx->utf8 = large;
    ctx->len = sizeof large;
    ctx->cursor = ctx->selection_anchor = 2700;
    update(server, pl);
    OT_EXPECT(strlen(surrounding) == 3999 && !memcmp(surrounding, large, 3999));
    OT_EXPECT(cursor == 1998 && anchor == cursor);
    memcpy(large + 2700, "乙", 3);
    const unsigned before_change = reports;
    update(server, pl);
    OT_EXPECT(reports == before_change + 1 && !memcmp(surrounding + cursor, "乙", 3));
    const unsigned initial = reports;
    memcpy(large, "甲", 3);
    update(server, pl);
    OT_EXPECT(reports == initial);
    ctx->cursor = 2;
    ctx->selection_anchor = 3000;
    update(server, pl);
    OT_EXPECT(cursor == 0 && anchor == 3000 && !memcmp(surrounding, large, 3999));
    ctx->cursor = UINT32_MAX;
    update(server, pl);
    OT_EXPECT(cursor == 3999 && anchor == 1599);
    OT_EXPECT(strlen(surrounding) == 3999);

    memset(large, 'a', sizeof large);
    ctx->cursor = 4500;
    ctx->selection_anchor = 500;
    update(server, pl);
    OT_EXPECT(strlen(surrounding) == 4000 && anchor == 0 && cursor == 4000);
    /* Do not send a partial selection or leave an earlier one active. */
    const unsigned last = reports, before = commits;
    ctx->selection_anchor--;
    update(server, pl);
    update(server, pl);
    OT_EXPECT(reports == last && commits == before + 2);
    ctx->selection_anchor++;
    update(server, pl);
    OT_EXPECT(reports == last + 1 && commits == before + 4);
    ctx->password = true;
    update(server, pl);
    OT_EXPECT(reports == last + 1 && !pl->ime.active);
    *ctx = (portico_window_text_context){.utf8 = "", .field_id = 42};
    update(server, pl);
    OT_EXPECT(reports == last + 2 && !surrounding[0] && !cursor && !anchor);
    update(server, pl);
    OT_EXPECT(reports == last + 2);
}

int main(void) {
    int pair[2];
    OT_REQUIRE(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) == 0);
    struct wl_display *server = wl_display_create();
    OT_REQUIRE(server);
    const struct wl_interface *globals[] = {&zwp_text_input_manager_v3_interface,
                                            &wl_seat_interface, &wl_surface_interface};
    for (size_t i = 0; i < 3; ++i)
        OT_REQUIRE(wl_global_create(server, globals[i], 1, (void *)globals[i], bind_object));
    OT_REQUIRE(wl_client_create(server, pair[0]));
    const portico_window_ui_host ui = {};
    wp_platform pl = {.display = wl_display_connect_to_fd(pair[1]), .ui = &ui};
    OT_REQUIRE(pl.display);
    pl.registry = wl_display_get_registry(pl.display);
    const struct wl_registry_listener listener = {.global = advertise, .global_remove = removed};
    wl_registry_add_listener(pl.registry, &listener, &pl);
    requests(server, &pl);
    events(server, &pl);
    wp_ime_attach(&pl);
    requests(server, &pl);
    OT_REQUIRE(input && surface);
    wl_resource_post_event(input, 0, surface); /* enter */
    events(server, &pl);

    pl.ui_frame.text = (portico_window_text_context){.utf8 = "text",
                                                     .len = 4,
                                                     .cursor = 2,
                                                     .selection_anchor = 2,
                                                     .field_id = 11,
                                                     .caret = {8, 9, 1, 20}};
    wp_ime_update(&pl);
    requests(server, &pl);
    OT_EXPECT(enables == 0);
    pl.kb_focused = true;
    wp_ime_update(&pl);
    requests(server, &pl);
    OT_EXPECT(enables == 1 && reports == 1 && rectangles == 1 && commits > 0);
    OT_EXPECT(!strcmp(surrounding, "text") && cursor == 2 && anchor == 2);
    const unsigned initial = commits;
    wp_ime_update(&pl);
    requests(server, &pl);
    OT_EXPECT(commits == initial && reports == 1 && rectangles == 1);

    /* Deliver out of order. The protocol batch becomes visible on done. */
    portico_window__event_seam_configure(observe, nullptr);
    wl_resource_post_event(input, 2, "ime", 1, 3); /* preedit_string */
    wl_resource_post_event(input, 3, "X");         /* commit_string */
    wl_resource_post_event(input, 4, 2u, 1u);      /* delete_surrounding_text */
    events(server, &pl);
    OT_EXPECT(batches == 0);
    wl_resource_post_event(input, 5, initial); /* done */
    events(server, &pl);
    portico_window__event_seam_clear();
    OT_EXPECT(batches == 3);
    portico_window_input in = {};
    portico_window_input_drain(&pl.acc, &in, (portico_window_point){}, 0);
    wp_ime_drain(&pl, &in);
    OT_EXPECT(!strcmp(in.text_utf8, "X") && !strcmp(in.preedit_utf8, "ime"));
    OT_EXPECT(in.preedit_cursor == 1 && in.preedit_sel_hi == 3);
    OT_EXPECT(in.ime_delete_before == 2 && in.ime_delete_after == 1);
    portico_window_input_drain(&pl.acc, &in, (portico_window_point){}, 0);
    wp_ime_drain(&pl, &in);
    OT_EXPECT(in.text_utf8[0] == '\0' && in.ime_delete_before == 0 && in.ime_delete_after == 0);
    OT_EXPECT(!strcmp(in.preedit_utf8, "ime") && in.ime_field_id == 11);
    check_fields(server, &pl);
    check_limits(server, &pl);
    const unsigned ends = disables, starts = enables, previous = reports;

    pl.kb_focused = false;
    wp_ime_lost_focus(&pl);
    requests(server, &pl);
    OT_EXPECT(disables == ends + 1 && pl.acc.preedit[0] == '\0');
    wp_ime_detach(&pl);
    requests(server, &pl);
    OT_EXPECT(!input);
    wp_ime_attach(&pl);
    pl.kb_focused = true;
    wp_ime_update(&pl);
    requests(server, &pl);
    OT_EXPECT(input && enables == starts && reports == previous);
    wl_resource_post_event(input, 0, surface); /* enter on the new seat */
    events(server, &pl);
    update(server, &pl);
    OT_EXPECT(enables == starts + 1 && reports == previous + 1);
    wl_resource_post_event(input, 1, surface); /* leave invalidates the session */
    events(server, &pl);
    update(server, &pl);
    OT_EXPECT(!pl.ime.active && enables == starts + 1);
    wl_resource_post_event(input, 0, surface);
    events(server, &pl);
    update(server, &pl);
    OT_EXPECT(enables == starts + 2 && reports == previous + 2);
    wp_ime_detach(&pl);
    zwp_text_input_manager_v3_destroy(pl.ime.manager);
    wl_surface_destroy(pl.surface);
    wl_seat_destroy(pl.seat);
    wl_registry_destroy(pl.registry);
    requests(server, &pl);
    wl_display_disconnect(pl.display);
    wl_display_destroy_clients(server);
    wl_display_destroy(server);
    return OT_REPORT();
}
