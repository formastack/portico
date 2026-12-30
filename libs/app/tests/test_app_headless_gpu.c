/*
 * test_app_headless_gpu.c — GPU-backed headless portico_app integration test.
 *
 * Runs a real portico_app_opts application on a headless Vulkan offscreen
 * surface (via portico_render_frame_begin damage tracking), drives widgets
 * semantically through ui_driver, and verifies GPU readback pixels change
 * inside the interacted widget bounds with zero sway/compositor dependencies.
 */

#include "gfx_test.h"
#include "optics_test.h"
#include "ui_driver.h"

#include <portico/app.h>

#include <stdlib.h>

typedef struct gpu_app_state {
    int clicks;
    bool checked;
    uint32_t record_calls;
} gpu_app_state;

static void record_gpu_backdrop(optics_gfx_encoder *enc, float scale, void *user) {
    gpu_app_state *st = user;
    st->record_calls++;
    optics_gfx_encoder_scale(enc, &(optics_gfx_encoder_scale_opts){.sx = scale, .sy = scale});
    const optics_gfx_geometry geom = {
        .kind = OPTICS_GFX_GEOM_RECT,
        .rect = {.rect = {0.0f, 180.0f, 120.0f, 40.0f}},
    };
    const optics_gfx_brush brush = {
        .kind = OPTICS_GFX_BRUSH_SOLID,
        .opacity = 1.0f,
        .solid = {.color = optics_gfx_color_rgba(32, 96, 180, 255)},
    };
    optics_gfx_encoder_draw_geometry(
        enc, &(optics_gfx_encoder_draw_geometry_opts){.geom = &geom, .brush = &brush});
}

static void build_gpu_app(portico_ui *ui, const portico_ui_input *in, void *user) {
    (void)in;
    gpu_app_state *st = user;
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Headless GPU App"});
    portico_ui_row_begin(ui, nullptr);
    if (portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "go"}, .label = "Go"})
            .clicked)
        st->clicks++;
    portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){
                                .box = {.id = "opt"}, .label = "Enable", .value = &st->checked});
    portico_ui_row_end(ui);
}

int main(void) {
    optics_gfx_device *probe = optics_gfx_test_make_headless_device();
    if (!probe)
        OT_SKIP("no Vulkan device");
    optics_gfx_device_release(probe);

    gpu_app_state st = {};
    portico_app_headless_opts hl = {
        .app =
            {
                .title = "Headless GPU App",
                .width = 400,
                .height = 240,
                .dark = true,
                .build = build_gpu_app,
                .record = record_gpu_backdrop,
                .user = &st,
            },
        .scale = 1.0f,
        .gpu = true,
    };

    portico_driver drv = {};
    OT_REQUIRE(portico_driver_open(&drv, &hl) == OPTICS_GFX_OK);
    OT_EXPECT(st.record_calls >= 1u);

    portico_driver_node cb = {};
    OT_REQUIRE(portico_driver_find(&drv, PORTICO_WINDOW_ROLE_CHECKBOX, "Enable", &cb));

    uint8_t *before_px = nullptr;
    uint8_t *after_px = nullptr;
    uint32_t w = 0u, h = 0u;
    OT_REQUIRE(portico_driver_capture_alloc(&drv, &before_px, &w, &h) == OPTICS_GFX_OK);
    OT_EXPECT(w == 400u && h == 240u);

    OT_REQUIRE(portico_driver_click(&drv, PORTICO_WINDOW_ROLE_BUTTON, "Go") == OPTICS_GFX_OK);
    OT_EXPECT(st.clicks == 1);

    OT_REQUIRE(portico_driver_click(&drv, PORTICO_WINDOW_ROLE_CHECKBOX, "Enable") == OPTICS_GFX_OK);
    OT_EXPECT(st.checked);

    OT_REQUIRE(portico_driver_capture_alloc(&drv, &after_px, &w, &h) == OPTICS_GFX_OK);
    OT_EXPECT(portico_driver_diff_rect(&drv, before_px, after_px, cb.bounds, 16) > 10u);

    /* GPU resize + HiDPI 2.0x offscreen surface recreation and readback */
    OT_REQUIRE(portico_driver_resize(&drv, 480u, 300u) == OPTICS_GFX_OK);
    OT_REQUIRE(portico_driver_set_scale(&drv, 2.0f) == OPTICS_GFX_OK);
    uint8_t *hidpi_px = nullptr;
    OT_REQUIRE(portico_driver_capture_alloc(&drv, &hidpi_px, &w, &h) == OPTICS_GFX_OK);
    OT_EXPECT(w == 960u && h == 600u);
    free(hidpi_px);

    free(before_px);
    free(after_px);
    portico_driver_close(&drv);
    return OT_REPORT();
}
