/* A complete frame through the installed public API. */
#include "optics_test.h"

#include <optics/gfx/canvas.h>
#include <optics/gfx/canvas_cpu.h>
#include <portico/portico.h>

int main(void) {
    /* A complete frame through the public façade: create, build, publish,
     * activate, submit to the CPU canvas, and read the pixels back. */
    portico_ui *ui = nullptr;
    const portico_ui_theme initial_theme = portico_ui_theme_dark();
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){.theme = &initial_theme}, &ui) ==
               OPTICS_GFX_OK);
    portico_ui_input input = {.display_size = {160, 80}, .dt_seconds = 1.0f / 60.0f};
    portico_ui_begin(ui, &input);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "optics"});
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"});
    portico_ui_end(ui);
    portico_ui_stats stats = {};
    OT_EXPECT(portico_ui_get_stats(ui, &stats) && stats.overflow == 0);

    portico_ui_scene_snapshot *snapshot = nullptr;
    OT_REQUIRE(portico_ui_snapshot_create(ui, &snapshot) == OPTICS_GFX_OK);
    OT_REQUIRE(portico_ui_snapshot_activate(ui, snapshot) == OPTICS_GFX_OK);

    optics_gfx_canvas_desc desc = OPTICS_GFX_INIT(
        canvas_desc, .backend = OPTICS_GFX_CANVAS_BACKEND_CPU, .width = 160, .height = 80);
    optics_gfx_canvas *canvas = nullptr;
    OT_REQUIRE(optics_gfx_canvas_create(&desc, &canvas) == OPTICS_GFX_OK);
    optics_gfx_color clear = optics_gfx_color_rgba(0, 0, 0, 255);
    OT_REQUIRE(optics_gfx_canvas_begin(
                   canvas, &(optics_gfx_canvas_pass_desc){.type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                          .clear_color = &clear}) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_submit(snapshot, canvas) == OPTICS_GFX_OK);
    OT_REQUIRE(optics_gfx_canvas_end(canvas) == OPTICS_GFX_OK);

    uint32_t width = 0, height = 0, stride = 0;
    const uint8_t *pixels = optics_gfx_canvas_read_pixels(canvas, &width, &height, &stride);
    OT_REQUIRE(pixels != nullptr);
    OT_EXPECT(width == 160 && height == 80);
    size_t lit = 0;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint8_t *p = pixels + (size_t)y * stride + (size_t)x * 4u;
            if (p[0] + p[1] + p[2] > 30)
                lit++;
        }
    }
    OT_EXPECT(lit > 0);

    optics_gfx_canvas_release(canvas);
    portico_ui_snapshot_release(snapshot);
    portico_ui_release(ui);
    return OT_REPORT();
}
