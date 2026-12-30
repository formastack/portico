/*
 * interaction_session — a real host loop without a window.
 *
 * One synthetic session drives the public API the way window does: per-frame
 * input, a build callback, portico_ui_end, snapshot publication, activation, and a
 * CPU replay. It spans pointer interaction, focus/keyboard input, text, an
 * accessibility walk, and pixel output.
 *
 * This is deliberately not a widget unit test. A regression in the frame
 * lifecycle, input folding, snapshot handshake, or replay path breaks the
 * session even if every individual widget still passes its own test.
 */

#include "optics_test.h"
#include "ui_test.h"

#include <optics/gfx/canvas.h>
#include <optics/gfx/canvas_cpu.h>
#include <portico/ui.h>

#include <stdlib.h>
#include <string.h>

#define DISPLAY_W 420.0f
#define DISPLAY_H 220.0f
#define FRAME_W 420u
#define FRAME_H 220u
#define FRAME_BYTES (FRAME_W * FRAME_H * 4u)

typedef struct app_state {
    int clicks;
    bool wrap;
    float zoom;
    char name[64];
} app_state;

typedef struct session {
    portico_ui *ui;
    app_state state;
    portico_ui_response button;
    portico_ui_response checkbox;
    portico_ui_response name_field;
    uint32_t frames;
} session;

static void build(session *s) {
    portico_ui_label(s->ui, &(portico_ui_label_opts){.text = "Optics E2E session"});
    portico_ui_row_begin(s->ui, nullptr);
    s->button = portico_ui_button(
        s->ui, &(portico_ui_button_opts){.box = {.id = "new"}, .label = "New document"});
    if (s->button.clicked)
        s->state.clicks++;
    s->checkbox = portico_ui_checkbox(s->ui, &(portico_ui_checkbox_opts){.box = {.id = "wrap"},
                                                                         .label = "Wrap",
                                                                         .value = &s->state.wrap});
    portico_ui_flex(s->ui, 1.0f);
    portico_ui_slider(s->ui,
                      &(portico_ui_slider_opts){
                          .label = "Zoom", .value = &s->state.zoom, .min = 0.5f, .max = 4.0f});
    portico_ui_row_end(s->ui);

    s->name_field =
        portico_ui_textedit(s->ui, &(portico_ui_textedit_opts){.box = {.id = "name"},
                                                               .buf = s->state.name,
                                                               .cap = sizeof s->state.name,
                                                               .placeholder = "Document name"});
}

static void frame(session *s, portico_ui_input input) {
    input.display_size = (optics_gfx_point){DISPLAY_W, DISPLAY_H};
    input.dt_seconds = 1.0f / 60.0f;
    portico_ui_begin(s->ui, &input);
    build(s);
    portico_ui_test_end(s->ui);
    s->frames++;
    OT_EXPECT(portico_ui_test_overflow(s->ui) == 0);
    OT_EXPECT(portico_ui_test_duplicates(s->ui) == 0);
}

static optics_gfx_point centre_of(session *s, portico_ui_id id) {
    optics_gfx_rect rect = portico_ui_node_bounds(portico_ui_find(s->ui, id));
    return (optics_gfx_point){rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f};
}

static void click(session *s) {
    optics_gfx_point at = centre_of(s, s->button.id);
    portico_ui_input press = {.cursor = at,
                              .mouse_down[PORTICO_UI_MOUSE_LEFT] = true,
                              .mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true};
    frame(s, press);

    portico_ui_input release = {.cursor = at, .mouse_released[PORTICO_UI_MOUSE_LEFT] = true};
    frame(s, release);
}

static void toggle_checkbox(session *s) {
    optics_gfx_point at = centre_of(s, s->checkbox.id);
    portico_ui_input press = {.cursor = at,
                              .mouse_down[PORTICO_UI_MOUSE_LEFT] = true,
                              .mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true};
    frame(s, press);

    portico_ui_input release = {.cursor = at, .mouse_released[PORTICO_UI_MOUSE_LEFT] = true};
    frame(s, release);
}

static void type_name(session *s) {
    portico_ui_set_focus(s->ui, s->name_field.id);
    portico_ui_input typing = {};
    strncpy(typing.text_utf8, "atlas", sizeof typing.text_utf8 - 1);
    frame(s, typing);
}

static uint32_t count_a11y = 0;
static bool saw_button = false;
static bool saw_text = false;

static void visit(const portico_ui_semantics *semantics, optics_gfx_rect bounds, portico_ui_id id,
                  portico_ui_id parent, void *user) {
    (void)bounds;
    (void)id;
    (void)parent;
    (void)user;
    count_a11y++;
    if (semantics->role == PORTICO_UI_ROLE_BUTTON && semantics->name &&
        strcmp(semantics->name, "New document") == 0)
        saw_button = true;
    if (semantics->role == PORTICO_UI_ROLE_TEXTFIELD && semantics->value &&
        strcmp(semantics->value, "atlas") == 0)
        saw_text = true;
}

static void capture_cpu_frame(portico_ui *ui, uint8_t *out_pixels) {
    portico_ui_scene_snapshot *snapshot = nullptr;
    OT_REQUIRE(portico_ui_snapshot_create(ui, &snapshot) == OPTICS_GFX_OK);

    optics_gfx_canvas *canvas = nullptr;
    OT_REQUIRE(
        optics_gfx_canvas_create(&(optics_gfx_canvas_desc){.type = OPTICS_GFX_TYPE_CANVAS_DESC,
                                                           .backend = OPTICS_GFX_CANVAS_BACKEND_CPU,
                                                           .scale = 1.0f,
                                                           .width = FRAME_W,
                                                           .height = FRAME_H},
                                 &canvas) == OPTICS_GFX_OK);
    optics_gfx_color clear = optics_gfx_color_rgba(0, 0, 0, 255);
    OT_REQUIRE(optics_gfx_canvas_begin(
                   canvas, &(optics_gfx_canvas_pass_desc){.type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                          .clear_color = &clear}) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_submit(snapshot, canvas) == OPTICS_GFX_OK);
    OT_REQUIRE(optics_gfx_canvas_end(canvas) == OPTICS_GFX_OK);

    uint32_t width = 0, height = 0, stride = 0;
    const uint8_t *pixels = optics_gfx_canvas_read_pixels(canvas, &width, &height, &stride);
    OT_REQUIRE(pixels != nullptr && width == FRAME_W && height == FRAME_H);
    for (uint32_t y = 0; y < FRAME_H; ++y)
        memcpy(out_pixels + (size_t)y * FRAME_W * 4u, pixels + (size_t)y * stride, FRAME_W * 4u);

    optics_gfx_canvas_release(canvas);
    portico_ui_snapshot_release(snapshot);
}

static size_t diff_pixels_in_rect(const uint8_t *a, const uint8_t *b, optics_gfx_rect rect) {
    int x0 = (int)rect.x;
    int y0 = (int)rect.y;
    int x1 = (int)(rect.x + rect.w + 0.999f);
    int y1 = (int)(rect.y + rect.h + 0.999f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > (int)FRAME_W)
        x1 = (int)FRAME_W;
    if (y1 > (int)FRAME_H)
        y1 = (int)FRAME_H;

    size_t diff = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            size_t off = ((size_t)y * FRAME_W + (size_t)x) * 4u;
            if (abs((int)a[off + 0] - (int)b[off + 0]) + abs((int)a[off + 1] - (int)b[off + 1]) +
                    abs((int)a[off + 2] - (int)b[off + 2]) >
                16)
                diff++;
        }
    }
    return diff;
}

int main(void) {
    session s = {};
    const portico_ui_theme initial_theme = portico_ui_theme_dark();
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){.theme = &initial_theme}, &s.ui) ==
               OPTICS_GFX_OK);

    uint8_t *before_px = malloc(FRAME_BYTES);
    uint8_t *after_px = malloc(FRAME_BYTES);
    OT_REQUIRE(before_px != nullptr && after_px != nullptr);

    /* Frame 0: first layout. Nothing has been clicked. */
    frame(&s, (portico_ui_input){});
    optics_gfx_rect button_rect = portico_ui_node_bounds(portico_ui_find(s.ui, s.button.id));
    optics_gfx_rect checkbox_rect = portico_ui_node_bounds(portico_ui_find(s.ui, s.checkbox.id));
    optics_gfx_rect text_rect = portico_ui_node_bounds(portico_ui_find(s.ui, s.name_field.id));
    OT_EXPECT(button_rect.w > 0.0f && button_rect.h > 0.0f);
    OT_EXPECT(checkbox_rect.w > 0.0f && checkbox_rect.h > 0.0f);
    OT_EXPECT(text_rect.w > 0.0f && text_rect.h > 0.0f);
    OT_EXPECT(s.state.clicks == 0);
    capture_cpu_frame(s.ui, before_px);

    click(&s);
    OT_EXPECT(s.state.clicks == 1);
    OT_EXPECT(s.button.hovered);

    toggle_checkbox(&s);
    OT_EXPECT(s.state.wrap == true);

    type_name(&s);
    OT_EXPECT_STR_EQ(s.state.name, "atlas");
    OT_EXPECT(s.name_field.state & PORTICO_UI_STATE_FOCUSED);

    /* A stable frame must have a published, activated snapshot. */
    const uint64_t generation = portico_ui_generation(s.ui);
    OT_EXPECT(generation > 0);
    OT_EXPECT(portico_ui_last_presented_generation(s.ui) == generation);

    portico_ui_scene_snapshot *snapshot = nullptr;
    OT_REQUIRE(portico_ui_snapshot_create(s.ui, &snapshot) == OPTICS_GFX_OK);
    OT_REQUIRE(portico_ui_snapshot_display_list(snapshot) != nullptr);
    OT_EXPECT(optics_gfx_display_list_command_count(portico_ui_snapshot_display_list(snapshot)) >
              0);

    count_a11y = 0;
    saw_button = false;
    saw_text = false;
    portico_ui_snapshot_accessibility_walk(snapshot, visit, nullptr);
    OT_EXPECT(count_a11y > 0);
    OT_EXPECT(saw_button);
    OT_EXPECT(saw_text);

    capture_cpu_frame(s.ui, after_px);

    size_t lit = 0;
    for (uint32_t i = 0; i < FRAME_W * FRAME_H; ++i) {
        const uint8_t *p = after_px + (size_t)i * 4u;
        if (p[0] + p[1] + p[2] > 30)
            lit++;
    }
    OT_EXPECT(lit > 1000);

    /* Visual mutations must land specifically inside the checkbox and textedit
     * bounds — proving the visual replay reflects interactive state changes. */
    OT_EXPECT(diff_pixels_in_rect(before_px, after_px, checkbox_rect) > 10);
    OT_EXPECT(diff_pixels_in_rect(before_px, after_px, text_rect) > 10);

    free(before_px);
    free(after_px);
    portico_ui_snapshot_release(snapshot);
    portico_ui_release(s.ui);
    return OT_REPORT();
}
