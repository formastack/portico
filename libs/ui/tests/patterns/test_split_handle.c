/* test_split_handle.c — split divider drags relative to the press, on both axes. */

#include "optics_test.h"
#include "ui_test.h"
#include <optics/gfx/canvas_cpu.h>
#include <portico/ui/patterns.h>

/* [lead][pane: size][rest] along the chosen axis. */
static bool build(portico_ui *ui, const portico_ui_input *in, portico_ui_axis axis, float lead,
                  float *size) {
    portico_ui_begin(ui, in);
    const portico_ui_theme theme = portico_ui_get_theme(ui);
    const portico_ui_layout_opts box = {.box = {.flex = 1.0f}, .cross = PORTICO_UI_STRETCH};
    if (axis == PORTICO_UI_COLUMN)
        portico_ui_column_begin(ui, &box);
    else
        portico_ui_row_begin(ui, &box);
    portico_ui_spacer(ui, lead);
    const portico_ui_id leading = portico_ui_current_id(ui, "leading");
    const portico_ui_id trailing = portico_ui_current_id(ui, "trailing");
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){
                                    .box = {.id = "leading",
                                            .width = axis == PORTICO_UI_ROW ? *size : 0.0f,
                                            .height = axis == PORTICO_UI_COLUMN ? *size : 0.0f},
                                    .bg = theme.color_surface,
                                });
    portico_ui_close(ui);
    const bool changed = portico_ui_split_handle(ui, "split", size,
                                                 &(portico_ui_split_opts){
                                                     .axis = axis,
                                                     .min_size = 40.0f,
                                                     .max_size = 300.0f,
                                                     .handle_width = 1.0f,
                                                     .hit_expand = 4.0f,
                                                 });
    const portico_ui_response split_r = portico_ui_get_response(ui);
    OT_EXPECT(((split_r.state & PORTICO_UI_STATE_DRAGGED) != 0) == split_r.pressed);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){
                                    .box = {.id = "trailing", .flex = 1.0f},
                                    .cross = PORTICO_UI_STRETCH,
                                    .bg = theme.color_surface_sunken,
                                });
    /* The grab area takes priority over an interactive widget that reaches it. */
    const portico_ui_response button =
        portico_ui_button(ui, &(portico_ui_button_opts){
                                  .box = {.id = "trailing_button", .flex = 1.0f},
                                  .variant = PORTICO_UI_BUTTON_SUBTLE,
                                  .skip_tab = true,
                              });
    OT_EXPECT(!button.clicked);
    portico_ui_close(ui);
    portico_ui_close(ui);
    portico_ui_test_end(ui);
    const portico_ui_node *before = portico_ui_find(ui, leading);
    const portico_ui_node *after = portico_ui_find(ui, trailing);
    OT_REQUIRE(before && after);
    const optics_gfx_rect a = portico_ui_node_bounds(before);
    const optics_gfx_rect b = portico_ui_node_bounds(after);
    if (axis == PORTICO_UI_ROW) {
        OT_EXPECT_NEAR(a.x + a.w, b.x, 0.01f);
        OT_EXPECT_NEAR(b.x, lead + *size, 0.01f);
    } else {
        OT_EXPECT_NEAR(a.y + a.h, b.y, 0.01f);
        OT_EXPECT_NEAR(b.y, lead + *size, 0.01f);
    }
    return changed;
}

static void expect_clean_boundary(portico_ui *ui, bool stacked, uint32_t edge) {
    optics_gfx_canvas *canvas = nullptr;
    const optics_gfx_canvas_desc desc = OPTICS_GFX_INIT(
        canvas_desc, .backend = OPTICS_GFX_CANVAS_BACKEND_CPU, .width = 600, .height = 400);
    OT_REQUIRE(optics_gfx_canvas_create(&desc, &canvas) == OPTICS_GFX_OK);
    const portico_ui_theme theme = portico_ui_get_theme(ui);
    OT_REQUIRE(optics_gfx_canvas_begin(
                   canvas, &(optics_gfx_canvas_pass_desc){.type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                          .clear_color = &theme.color_bg}) ==
               OPTICS_GFX_OK);
    OT_REQUIRE(portico_ui_test_snapshot_render(ui, canvas) == OPTICS_GFX_OK);
    OT_REQUIRE(optics_gfx_canvas_end(canvas) == OPTICS_GFX_OK);
    uint32_t stride = 0;
    const uint8_t *pixels = optics_gfx_canvas_cpu_pixels(canvas, nullptr, nullptr, &stride);
    OT_REQUIRE(pixels);
    for (uint32_t i = edge - 6; i < edge + 6; i++) {
        uint8_t rgba[4];
        optics_gfx_color_unpack(i < edge ? theme.color_surface : theme.color_surface_sunken,
                                &rgba[0], &rgba[1], &rgba[2], &rgba[3]);
        const uint32_t x = stacked ? 200 : i;
        const uint32_t y = stacked ? i : 200;
        OT_EXPECT_MEM_EQ(pixels + (size_t)y * stride + x * 4u, rgba, sizeof rgba);
    }
    optics_gfx_canvas_release(canvas);
}

static void drag_case(portico_ui *ui, portico_ui_axis axis) {
    const bool col = axis == PORTICO_UI_COLUMN;
    const float lead = 50.0f;
    float size = 100.0f;
    portico_ui_input in = {.display_size = {600, 400}, .dt_seconds = 0.016f};
    const portico_ui_cursor_hint resize =
        col ? PORTICO_UI_CURSOR_RESIZE_NS : PORTICO_UI_CURSOR_RESIZE_EW;

    OT_EXPECT(!build(ui, &in, axis, lead, &size));
    const uint32_t edge = (uint32_t)(lead + size);
    expect_clean_boundary(ui, col, edge);

    const float grab_before = lead + size - 3.0f;
    in.cursor =
        col ? (optics_gfx_point){200.0f, grab_before} : (optics_gfx_point){grab_before, 200.0f};
    OT_EXPECT(!build(ui, &in, axis, lead, &size));
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == resize);
    expect_clean_boundary(ui, col, edge);

    const float grab = lead + size + 3.0f;
    in.cursor = col ? (optics_gfx_point){200.0f, grab} : (optics_gfx_point){grab, 200.0f};
    OT_EXPECT(!build(ui, &in, axis, lead, &size));
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == resize);
    expect_clean_boundary(ui, col, edge);
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    OT_EXPECT(!build(ui, &in, axis, lead, &size)); /* press alone moves nothing */
    OT_EXPECT(size == 100.0f);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == resize);
    expect_clean_boundary(ui, col, edge);

    /* Drag +30: the pane grows by exactly the travel, wherever it sits. */
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
    if (col)
        in.cursor.y += 30.0f;
    else
        in.cursor.x += 30.0f;
    OT_EXPECT(build(ui, &in, axis, lead, &size));
    OT_EXPECT(size == 130.0f);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == resize);

    /* Far past the limit clamps to max_size; capture holds off the strip. */
    if (col)
        in.cursor.y += 1000.0f;
    else
        in.cursor.x += 1000.0f;
    OT_EXPECT(build(ui, &in, axis, lead, &size));
    OT_EXPECT(size == 300.0f);

    /* Release ends the drag: further motion changes nothing. */
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    (void)build(ui, &in, axis, lead, &size);
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = false;
    in.cursor = (optics_gfx_point){10.0f, 10.0f};
    OT_EXPECT(!build(ui, &in, axis, lead, &size));
    OT_EXPECT(size == 300.0f);

    /* Keyboard: Tab focuses the handle (the only Tab stop), then the arrow
     * keys along its axis step it, and Home jumps to min_size. */
    const portico_ui_input idle = {.display_size = {600, 400}, .dt_seconds = 0.016f};
    portico_ui_input key = idle;
    key.key_count = 1;
    key.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_TAB, .pressed = true};
    (void)build(ui, &key, axis, lead, &size);
    key.keys[0] = (portico_ui_key_event){.key = col ? PORTICO_UI_KEY_UP : PORTICO_UI_KEY_LEFT,
                                         .pressed = true};
    OT_EXPECT(build(ui, &key, axis, lead, &size));
    OT_EXPECT(size == 292.0f);
    /* The cross-axis arrows are not the handle's. */
    key.keys[0] = (portico_ui_key_event){.key = col ? PORTICO_UI_KEY_LEFT : PORTICO_UI_KEY_UP,
                                         .pressed = true};
    OT_EXPECT(!build(ui, &key, axis, lead, &size));
    key.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_HOME, .pressed = true};
    OT_EXPECT(build(ui, &key, axis, lead, &size));
    OT_EXPECT(size == 40.0f);
}

int main(void) {
    portico_ui *ui = nullptr;
    const portico_ui_theme initial_theme = portico_ui_theme_dark();
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.theme = &initial_theme}, &ui) == OPTICS_GFX_OK);
    drag_case(ui, PORTICO_UI_ROW);
    portico_ui_release(ui);

    ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    drag_case(ui, PORTICO_UI_COLUMN);
    portico_ui_release(ui);
    return OT_REPORT();
}
