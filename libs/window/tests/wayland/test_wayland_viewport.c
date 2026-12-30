/* Three real commits on one wl_surface. The companion checks the viewport
 * state applied to each attachment on the wire, independently of the host. */
#include "optics_test.h"
#include <portico/window.h>
#include <portico/window/presentation.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

typedef struct probe {
    struct wl_shm *shm;
    bool viewporter, committed_padding;
    portico_window_ticket ticket;
    unsigned commits;
} probe;

static void global(void *user, struct wl_registry *registry, uint32_t name, const char *interface,
                   uint32_t version) {
    probe *p = user;
    if (!strcmp(interface, wl_shm_interface.name) && !p->shm)
        p->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
    if (!strcmp(interface, "wp_viewporter"))
        p->viewporter = true;
}

static void removed(void *user, struct wl_registry *registry, uint32_t name) {}

static portico_window_result configure(void *user, const portico_window_surface *surface,
                                       const portico_window_ui_services *services, bool dark) {
    static const struct wl_registry_listener listener = {.global = global,
                                                         .global_remove = removed};
    probe *p = user;
    struct wl_registry *registry = wl_display_get_registry(surface->display);
    OT_REQUIRE(registry);
    OT_REQUIRE(wl_registry_add_listener(registry, &listener, p) == 0);
    OT_REQUIRE(wl_display_roundtrip(surface->display) >= 0);
    wl_registry_destroy(registry);
    OT_REQUIRE(p->shm);
    return PORTICO_WINDOW_OK;
}

static bool publish(void *user, const portico_window_ticket *ticket) {
    probe *p = user;
    const portico_window_state state = portico_window_get_state();
    const bool can_crop = p->viewporter && !state.maximized && !state.fullscreen;
    OT_REQUIRE(ticket->crop_to_surface == can_crop);
    p->ticket = *ticket;
    return true;
}

static const portico_window_ticket *claim(void *user) {
    return &((probe *)user)->ticket;
}

static struct wl_buffer *make_buffer(struct wl_shm *shm, uint32_t width, uint32_t height) {
    OT_REQUIRE(width > 0 && height > 0 && width <= 16384 && height <= 16384);
    const int size = (int)(4 * width * height);
    int fd = memfd_create("portico-viewport", MFD_CLOEXEC);
    OT_REQUIRE(fd >= 0 && ftruncate(fd, size) == 0);
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
    close(fd);
    OT_REQUIRE(pool);
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, (int)width, (int)height,
                                                         (int)(4 * width), WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
    OT_REQUIRE(buffer);
    return buffer;
}

static portico_window_result draw(void *user, const portico_window_commit *commit,
                                  portico_window_timing *timing) {
    probe *p = user;
    const portico_window_ticket *t = &p->ticket;
    const portico_window_surface *s = &t->surface;
    const bool padded = t->crop_to_surface && p->commits == 1;
    const uint32_t w = s->width + (padded ? 13u : 0u);
    const uint32_t h = s->height + (padded ? 7u : 0u);
    struct wl_buffer *buffer = make_buffer(p->shm, w, h);
    fprintf(stderr, "probe: logical=%dx%d pixels=%ux%u fractional=%d\n", t->width, t->height,
            s->width, s->height, t->fractional_viewport);
    commit->begin(commit->user, w, h);
    wl_surface_attach(s->window, buffer, 0, 0);
    wl_surface_damage(s->window, 0, 0, INT32_MAX, INT32_MAX);
    wl_surface_commit(s->window);
    commit->end(commit->user, true);
    p->committed_padding |= padded;
    wl_buffer_destroy(buffer); /* Its backing memory is never reused. */
    if (++p->commits == 3) {
        /* Observe any protocol error from the last commit before teardown. */
        OT_REQUIRE(wl_display_roundtrip(s->display) >= 0);
        portico_window_close();
    } else {
        portico_window_request_animation_frame();
    }
    return PORTICO_WINDOW_OK;
}

static portico_window_result detach(void *user) {
    probe *p = user;
    wl_shm_destroy(p->shm);
    return PORTICO_WINDOW_OK;
}

static void shutdown(void *user) {}

int main(void) {
    OT_REQUIRE_CONFORMS();
    probe p = {};
    const portico_window_presenter presenter = {
        .user = &p,
        .has_content = true,
        .crop_to_surface = true,
        .configure = configure,
        .publish = publish,
        .claim = claim,
        .draw = draw,
        .detach = detach,
        .shutdown = shutdown,
    };
    const portico_window_opts opts = {
        .title = "Portico viewport",
        .app_id = "org.portico.viewport",
        .width = 320,
        .height = 240,
        .presenter = &presenter,
    };
    OT_REQUIRE(portico_window_run(&opts) == 0);
    OT_REQUIRE(p.commits == 3);
    OT_SKIP_IF(!p.committed_padding, p.viewporter ? "second frame was maximized or fullscreen"
                                                  : "compositor has no wp_viewporter");
    return OT_REPORT();
}
