/* Publication, presentation and failure semantics through the public snapshot
 * API. Private access covers scroll state and scratch-allocation failure. */
#include "../../src/internal.h"
#include "../../src/layout/scroll.h"
#include "optics_test.h"
#include "ui_test.h"
#include <optics/gfx/canvas_cpu.h>
#include <portico/ui/icon.h>
#include <stdlib.h>
#include <string.h>

static portico_ui_response build(portico_ui *ui, const portico_ui_input *in, float pad,
                                 const char *label) {
    portico_ui_begin(ui, in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.box = {.id = "panel"},
                                                       .padding = portico_ui_insets_all(pad)});
    portico_ui_response result = portico_ui_button(
        ui, &(portico_ui_button_opts){.label = label,
                                      .box = {.id = "action", .width = 80, .height = 30}});
    portico_ui_row_end(ui);
    portico_ui_end(ui); /* Deliberately do not activate the newly built geometry. */
    return result;
}

typedef struct {
    const char *expected;
    optics_gfx_rect bounds;
    unsigned buttons;
} semantic_check;

static void visit(const portico_ui_semantics *s, optics_gfx_rect bounds, portico_ui_id id,
                  portico_ui_id parent, void *user) {
    semantic_check *check = user;
    if (s->role != PORTICO_UI_ROLE_BUTTON)
        return;
    OT_EXPECT(s->name && strcmp(s->name, check->expected) == 0);
    check->bounds = bounds;
    check->buttons++;
}

static void delayed_presentation_and_owned_metadata(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 240}, .dt_seconds = .016f};
    portico_ui_response response = build(ui, &in, 0, "old");
    optics_gfx_rect original = portico_ui_node_bounds(portico_ui_find(ui, response.id));
    in.cursor = (optics_gfx_point){original.x + 5, original.y + 5};
    portico_ui_scene_snapshot *a = nullptr, *b = nullptr;
    OT_EXPECT(portico_ui_snapshot_create(ui, &a) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_last_presented_generation(ui) == 0);

    response = build(ui, &in, 60, "new");
    OT_EXPECT(!response.hovered); /* No snapshot was presented yet. */
    OT_EXPECT(portico_ui_snapshot_create(ui, &b) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(ui, a) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_last_presented_generation(ui) == portico_ui_snapshot_generation(a));
    response = build(ui, &in, 60, "new");
    OT_EXPECT(response.hovered); /* Input still targets the old visible geometry. */
    semantic_check old = {.expected = "old"};
    portico_ui_accessibility_walk(ui, visit, &old);
    OT_EXPECT(old.buttons == 1);
    OT_EXPECT_NEAR(old.bounds.x, original.x, .001f);

    OT_EXPECT(portico_ui_snapshot_activate(ui, b) == OPTICS_GFX_OK);
    response = build(ui, &in, 60, "new");
    OT_EXPECT(!response.hovered);
    OT_EXPECT(portico_ui_snapshot_activate(ui, a) == OPTICS_GFX_ERROR_INVALID_STATE);
    semantic_check current = {.expected = "new"};
    portico_ui_accessibility_walk(ui, visit, &current);
    OT_EXPECT(current.buttons == 1 && current.bounds.x > original.x + 30);

    portico_ui *foreign = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &foreign) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(foreign, b) == OPTICS_GFX_ERROR_INVALID_STATE);
    portico_ui_release(foreign);

    optics_gfx_canvas *canvas = nullptr;
    OT_EXPECT(
        optics_gfx_canvas_create(&(optics_gfx_canvas_desc){.type = OPTICS_GFX_TYPE_CANVAS_DESC,
                                                           .backend = OPTICS_GFX_CANVAS_BACKEND_CPU,
                                                           .scale = 1,
                                                           .width = 400,
                                                           .height = 240},
                                 &canvas) == OPTICS_GFX_OK);
    optics_gfx_color clear = 0;
    OT_EXPECT(optics_gfx_canvas_begin(
                  canvas, &(optics_gfx_canvas_pass_desc){.type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                         .clear_color = &clear}) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_submit(a, canvas) == OPTICS_GFX_OK);
    OT_EXPECT(optics_gfx_canvas_end(canvas) == OPTICS_GFX_OK);
    uint32_t stride = 0;
    const uint8_t *pixels = optics_gfx_canvas_read_pixels(canvas, nullptr, nullptr, &stride);
    size_t bytes = (size_t)stride * 240;
    uint8_t *reference = malloc(bytes);
    OT_EXPECT(reference != nullptr && pixels != nullptr);
    memcpy(reference, pixels, bytes);
    portico_ui_release(ui);
    old.buttons = 0;
    portico_ui_snapshot_accessibility_walk(a, visit, &old);
    OT_EXPECT(old.buttons == 1);
    OT_EXPECT(optics_gfx_canvas_begin(
                  canvas, &(optics_gfx_canvas_pass_desc){.type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                         .clear_color = &clear}) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_submit(a, canvas) == OPTICS_GFX_OK);
    OT_EXPECT(optics_gfx_canvas_end(canvas) == OPTICS_GFX_OK);
    pixels = optics_gfx_canvas_read_pixels(canvas, nullptr, nullptr, &stride);
    OT_EXPECT(memcmp(reference, pixels, bytes) == 0);
    free(reference);
    optics_gfx_canvas_release(canvas);
    portico_ui_snapshot_release(a);
    portico_ui_snapshot_release(b);
}

static void capture_failure_is_not_partial_success(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {100, 100}, .dt_seconds = .016f};
    portico_ui_begin(ui, &in);
    portico_ui_icon(ui, &(portico_ui_icon_opts){.id = PORTICO_UI_ICON_CHEVRON_RIGHT, .size = 24});
    portico_ui_end(ui);
    /* Arena exhaustion sets the frame overflow flag. Inject it directly to
     * verify failure propagation even when the cached icon needs no scratch. */
    ui->overflow = true;
    portico_ui_scene_snapshot *snapshot = (void *)(uintptr_t)1;
    OT_EXPECT(portico_ui_snapshot_create(ui, &snapshot) == OPTICS_GFX_ERROR_OUT_OF_MEMORY);
    OT_EXPECT(snapshot == nullptr);
    OT_EXPECT(portico_ui_last_presented_generation(ui) == 0);
    ui->overflow = false;
    OT_EXPECT(portico_ui_snapshot_create(ui, &snapshot) == OPTICS_GFX_OK);
    OT_EXPECT(snapshot != nullptr);
    portico_ui_snapshot_release(snapshot);
    portico_ui_release(ui);
}

static void unpublished_content_remains_dirty(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 240}, .dt_seconds = .016f, .cursor = {-100, -100}};
    portico_ui_scene_snapshot *snapshot = nullptr;
    build(ui, &in, 0, "old");
    OT_EXPECT(portico_ui_snapshot_create(ui, &snapshot) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(ui, snapshot) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(snapshot);
    build(ui, &in, 0, "new");
    OT_EXPECT(portico_ui_snapshot_create(ui, &snapshot) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(snapshot); /* Compiled, but presentation was dropped. */
    build(ui, &in, 0, "new");
    OT_EXPECT(portico_ui_frame_needs_repaint(ui));
    portico_ui_release(ui);
}

static portico_ui_node *build_scroll(portico_ui *ui, const portico_ui_input *input, float offset) {
    portico_ui_begin(ui, input);
    portico_ui_scroll_begin(
        ui, &(portico_ui_scroll_opts){.box = {.id = "scroll", .width = 200, .height = 80}});
    for (int i = 0; i < 20; i++) {
        portico_ui_push_id_int(ui, i);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "Item", .box = {.height = 20}});
        portico_ui_pop_id(ui);
    }
    portico_ui_scroll_end(ui);
    if (offset >= 0)
        portico_ui_scroll_to(ui, &(portico_ui_scroll_to_opts){.id = "scroll", .x = 0, .y = offset});
    portico_ui_end(ui);
    return portico_ui_node_first_child(portico_ui_root(ui));
}

static void scrollbar_input_uses_presented_geometry(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input input = {
        .display_size = {400, 240}, .dt_seconds = .016f, .cursor = {-100, -100}};
    portico_ui_node *node = build_scroll(ui, &input, 0);
    portico_ui_scene_snapshot *snapshot = nullptr;
    OT_EXPECT(portico_ui_snapshot_create(ui, &snapshot) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(ui, snapshot) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(snapshot);
    const portico_ui_scroll_state *initial = portico_ui_node_state(node, sizeof(*initial), nullptr);
    float width = ui->theme.scrollbar_width;
    float edge = ui->theme.scrollbar_edge_inset;
    portico_ui_scroll_geometry visible = {
        .thumb = {node->final_rect.x + node->final_rect.w - width - edge,
                  node->final_rect.y + initial->thumb_y, width, initial->thumb_h},
        .track_len = initial->track_len,
        .scroll_range = initial->scroll_range,
    };
    OT_EXPECT(visible.thumb.h > 0 && visible.track_len > 0);
    build_scroll(ui, &input, 200); /* Layout advances while the old thumb stays visible. */
    input.cursor = (optics_gfx_point){visible.thumb.x + visible.thumb.w / 2,
                                      visible.thumb.y + visible.thumb.h / 2};
    input.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    input.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    node = build_scroll(ui, &input, -1);
    portico_ui_scroll_state *state = portico_ui_node_state(node, sizeof(*state), nullptr);
    OT_EXPECT(state->dragging);
    input.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
    input.cursor.y += 5;
    node = build_scroll(ui, &input, -1);
    state = portico_ui_node_state(node, sizeof(*state), nullptr);
    OT_EXPECT_NEAR(state->offset_y, 5 * visible.scroll_range / visible.track_len, .001f);
    portico_ui_release(ui);
}

int main(void) {
    delayed_presentation_and_owned_metadata();
    scrollbar_input_uses_presented_geometry();
    unpublished_content_remains_dirty();
    capture_failure_is_not_partial_success();
    return OT_REPORT();
}
