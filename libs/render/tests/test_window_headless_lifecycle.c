#include "optics_test.h"
#include <portico/render.h>

#include <portico/render/headless.h>

typedef struct fixture {
    unsigned jobs, stops, destroys;
} fixture;

static void posted(void *user) {
    fixture *f = user;
    OT_EXPECT(!f->stops && !f->destroys);
    ++f->jobs;
}

static bool start_ui(void *user, const portico_render_start_info *info) {
    OT_EXPECT(portico_window_post_to_main_thread(posted, user) == 0);
    return true;
}

static bool reject_app(optics_gfx_device *device, void *user) {
    return false;
}

static void stop_app(optics_gfx_device *device, void *user) {
    OT_EXPECT(false);
}

static void stop_ui(void *user) {
    fixture *f = user;
    OT_EXPECT(f->jobs == 1 && !f->destroys);
    OT_EXPECT(portico_window_post_to_main_thread(posted, user) == -1);
    ++f->stops;
}

static void destroy_ui(void *user) {
    fixture *f = user;
    OT_EXPECT(f->stops == 1);
    ++f->destroys;
}

static void test_start_rollback(void) {
    fixture f = {};
    const portico_render_host ui = {
        .window.user = &f, .start = start_ui, .stop = stop_ui, .destroy = destroy_ui};
    const portico_render_headless_desc opts = {
        .width = 16, .height = 16, .ui = &ui, .start = reject_app, .stop = stop_app, .user = &f};
    portico_render_headless *session = nullptr;
    OT_EXPECT(portico_render_headless_create(&opts, &session) == OPTICS_GFX_ERROR_BACKEND_FAILURE);
    OT_EXPECT(!session && f.jobs == 1 && f.stops == 1 && f.destroys == 1);
}

static void record(optics_gfx_encoder *encoder, float scale, void *user) {
    optics_gfx_encoder_save(encoder);
    if (*(bool *)user)
        optics_gfx_encoder_restore(encoder);
}

static void test_record_recovery(void) {
    bool balanced = true;
    const portico_render_headless_desc opts = {
        .width = 4, .height = 4, .record = record, .user = &balanced};
    portico_render_headless *s = nullptr;
    OT_REQUIRE(portico_render_headless_create(&opts, &s) == OPTICS_GFX_OK);
    uint8_t pixels[4 * 4 * 4];
    OT_EXPECT(portico_render_headless_read_pixels(s, pixels, sizeof pixels) ==
              OPTICS_GFX_ERROR_INVALID_STATE);
    OT_REQUIRE(portico_render_headless_step(s, 0) == OPTICS_GFX_OK);
    OT_EXPECT(portico_render_headless_read_pixels(s, pixels, sizeof pixels - 1) ==
              OPTICS_GFX_ERROR_INVALID_ARGUMENT);
    balanced = false;
    OT_EXPECT(portico_render_headless_step(s, 0) == OPTICS_GFX_ERROR_INVALID_STATE);
    OT_EXPECT(!portico_render_headless_last_presented(s));
    OT_EXPECT(portico_render_headless_frame_count(s) == 1);
    OT_EXPECT(portico_render_headless_read_pixels(s, pixels, sizeof pixels) ==
              OPTICS_GFX_ERROR_INVALID_STATE);
    balanced = true;
    OT_REQUIRE(portico_render_headless_step(s, 0) == OPTICS_GFX_OK);
    OT_EXPECT(portico_render_headless_read_pixels(s, pixels, sizeof pixels) == OPTICS_GFX_OK);
    OT_EXPECT(portico_render_headless_frame_count(s) == 2);
    portico_render_headless_destroy(s);
}

int main(void) {
    test_start_rollback();
    test_record_recovery();
    portico_render_headless *win = nullptr;
    OT_REQUIRE(portico_render_headless_create(
                   &(portico_render_headless_desc){.width = 160, .height = 120, .scale = 1.0f},
                   &win) == OPTICS_GFX_OK);
    OT_REQUIRE(win != nullptr);
    OT_REQUIRE(portico_render_headless_step(win, 1.0f / 60.0f) == OPTICS_GFX_OK);
    uint32_t pw = 0, ph = 0;
    OT_EXPECT(portico_render_headless_pixel_size(win, &pw, &ph));
    OT_EXPECT(pw == 160u && ph == 120u);
    portico_render_headless_destroy(win);
    return OT_REPORT();
}
