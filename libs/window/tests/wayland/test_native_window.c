/* A client supplies its own Wayland buffer. No renderer or GPU is involved. */
#include "optics_test.h"
#include "wayland/wayland_test_pointer.h"
#include <portico/window.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

/* Map the first buffer and apply the compositor's tiled size before aiming
 * at the middle of the output. */
static constexpr unsigned injection_frame = 3;

typedef struct fixture {
    struct wl_shm *shm;
    struct wl_buffer *buffers[injection_frame];
    unsigned frames, resumes, pauses, detaches, posts;
    unsigned presses, releases, scrolls;
    bool reject, pointer;
} fixture;
static void global(void *data, struct wl_registry *registry, uint32_t name, const char *iface,
                   uint32_t version) {
    fixture *f = data;
    if (!strcmp(iface, wl_shm_interface.name) && !f->shm)
        f->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
}
static void removed(void *data, struct wl_registry *registry, uint32_t name) {}
static const struct wl_registry_listener listener = {.global = global, .global_remove = removed};

static bool attach(void *user, const portico_window_surface *surface) {
    fixture *f = user;
    OT_EXPECT(surface->kind == PORTICO_WINDOW_SURFACE_WAYLAND);
    OT_EXPECT(surface->display && surface->window && surface->scale > 0);
    portico_window_surface queried = {};
    OT_EXPECT(portico_window_get_native_surface(&queried));
    OT_EXPECT(queried.kind == PORTICO_WINDOW_SURFACE_WAYLAND &&
              queried.display == surface->display && queried.window == surface->window &&
              queried.width == surface->width && queried.height == surface->height);
    /* A nested loop must leave the original event callbacks intact. */
    OT_EXPECT(portico_window_run(&(portico_window_opts){}) != 0);
    if (f->reject)
        return false;
    struct wl_registry *registry = wl_display_get_registry(surface->display);
    if (!registry)
        return false;
    wl_registry_add_listener(registry, &listener, f);
    const int result = wl_display_roundtrip(surface->display);
    wl_registry_destroy(registry);
    if (result < 0 || !f->shm) {
        if (f->shm)
            wl_shm_destroy(f->shm);
        return false;
    }
    return true;
}
static portico_window_event_disposition on_event(portico_window_event *ev, void *user) {
    fixture *f = user;
    if (ev->type == PORTICO_WINDOW_EVENT_RESUMED || ev->type == PORTICO_WINDOW_EVENT_PAUSED) {
        OT_EXPECT(ev->flags & PORTICO_WINDOW_EVENT_F_UNDROPPABLE);
        if (ev->type == PORTICO_WINDOW_EVENT_RESUMED)
            f->resumes++;
        else
            f->pauses++;
        return PORTICO_WINDOW_EVENT_DROP;
    }
    if (f->pointer) {
        if (ev->type == PORTICO_WINDOW_EVENT_POINTER_BUTTON &&
            ev->button.button == PORTICO_WINDOW_BUTTON_LEFT) {
            if (ev->button.pressed)
                ++f->presses;
            else
                ++f->releases;
        }
        if (ev->type == PORTICO_WINDOW_EVENT_SCROLL)
            ++f->scrolls;
    }
    return PORTICO_WINDOW_EVENT_PASS;
}
static void before_detach(void *user) {
    fixture *f = user;
    OT_EXPECT(!f->detaches && !f->pauses);
    ++f->posts;
}
static void detach(void *user) {
    fixture *f = user;
    OT_EXPECT(f->pauses == 1 && f->posts == 1);
    OT_EXPECT(portico_window_post_to_main_thread(before_detach, f) == -1);
    for (unsigned i = 0; i < injection_frame; ++i)
        if (f->buffers[i])
            wl_buffer_destroy(f->buffers[i]);
    wl_shm_destroy(f->shm);
    f->detaches++;
}
static bool frame(void *user, const portico_window_surface *s, const portico_window_input *input) {
    fixture *f = user;
    OT_EXPECT(f->resumes == 1 && !f->pauses);
    OT_EXPECT(input->display_size.x > 0 && input->display_size.y > 0);
    ++f->frames;
    if (f->frames == (f->pointer ? injection_frame + 1 : 2)) {
        if (f->pointer) {
            OT_EXPECT(f->presses == 1 && f->releases == 1 && f->scrolls == 1);
            OT_EXPECT(input->mouse_pressed[PORTICO_WINDOW_BUTTON_LEFT]);
            OT_EXPECT(input->mouse_released[PORTICO_WINDOW_BUTTON_LEFT]);
            OT_EXPECT(!input->mouse_down[PORTICO_WINDOW_BUTTON_LEFT]);
            OT_EXPECT(input->scroll_y == -1.0f && input->scroll_pixels_y == 0.0f);
        }
        OT_EXPECT(portico_window_post_to_main_thread(before_detach, f) == 0);
        portico_window_close();
        return true;
    }
    if (f->frames == injection_frame) {
        /* Only on the private compositor. Deliver edges after the current
         * input snapshot and before the next commit can grant another frame.
         * An early wake must leave them intact for the raw callback. */
        portico_window_set_frame_policy(PORTICO_WINDOW_FRAME_STATIC);
        OT_REQUIRE(test_pointer_move());
        OT_REQUIRE(test_pointer_scroll_and_click());
        OT_REQUIRE(wl_display_roundtrip(s->display) >= 0);
        OT_EXPECT(f->presses == 1 && f->releases == 1 && f->scrolls == 1);
        portico_window_schedule_wake_ms(1);
    }
    if (!s->width || !s->height || s->width > 8192 || s->height > 8192)
        return false;
    int fd = memfd_create("portico-native", MFD_CLOEXEC);
    if (fd < 0)
        return false;
    const int size = (int)(4 * s->width * s->height);
    struct wl_shm_pool *pool =
        ftruncate(fd, size) == 0 ? wl_shm_create_pool(f->shm, fd, size) : nullptr;
    close(fd);
    if (!pool)
        return false;
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(
        pool, 0, (int)s->width, (int)s->height, (int)(4 * s->width), WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
    if (!buffer)
        return false;
    f->buffers[f->frames - 1] = buffer;
    wl_surface_attach(s->window, buffer, 0, 0);
    wl_surface_damage(s->window, 0, 0, INT32_MAX, INT32_MAX);
    wl_surface_commit(s->window);
    if (f->frames < injection_frame)
        portico_window_request_animation_frame();
    return true;
}
int main(void) {
    OT_REQUIRE_CONFORMS();
    fixture f = {.reject = true};
    const portico_window_opts opts = {.width = 160,
                                      .height = 120,
                                      .attach = attach,
                                      .frame = frame,
                                      .on_event = on_event,
                                      .detach = detach,
                                      .user = &f};
    OT_EXPECT(portico_window_run(&opts) != 0);
    OT_EXPECT(!f.resumes && !f.pauses && !f.detaches && !f.frames);
    /* A dormant headless session must not capture native posts. */
    portico_window_headless *spare = nullptr;
    OT_REQUIRE(portico_window_headless_create(&(portico_window_headless_desc){}, &spare));
    f.reject = false;
    const char *inject = getenv("OPTICS_TEST_VIRTUAL_POINTER");
    f.pointer = inject && !strcmp(inject, "1");
    if (f.pointer)
        OT_REQUIRE(test_pointer_open());
    OT_REQUIRE(portico_window_run(&opts) == 0);
    if (f.pointer)
        test_pointer_close();
    OT_EXPECT(f.resumes == 1 && f.pauses == 1 && f.detaches == 1);
    OT_EXPECT(f.frames == (f.pointer ? injection_frame + 1 : 2));
    OT_EXPECT(f.posts == 1);
    OT_REQUIRE(portico_window_headless_step(spare, 0));
    portico_window_headless_destroy(spare);
    OT_EXPECT(f.posts == 1);
    return OT_REPORT();
}
