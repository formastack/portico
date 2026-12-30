/* test_widgets.c — widget behaviours: scrollbar thumb dragging,
 * label sizing, outlines, and text wrapping. */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static void test_scroll_thumb_drag(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    /* frame 1: build */
    portico_ui_begin(ui, &in);
    portico_ui_size(ui, 0, 80);
    portico_ui_scroll_begin(ui, &(portico_ui_scroll_opts){.box = {.id = "sc"}});
    for (int i = 0; i < 30; i++) {
        char lbl[16];
        snprintf(lbl, sizeof lbl, "line %d", i);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = lbl});
    }
    portico_ui_scroll_end(ui);
    portico_ui_test_end(ui);

    /* frame 2: scroll so thumb appears */
    portico_ui_input in2 = in;
    in2.scroll_y = -3.0f;
    portico_ui_begin(ui, &in2);
    portico_ui_size(ui, 0, 80);
    portico_ui_scroll_begin(ui, &(portico_ui_scroll_opts){.box = {.id = "sc"}});
    for (int i = 0; i < 30; i++) {
        char lbl[16];
        snprintf(lbl, sizeof lbl, "line %d", i);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = lbl});
    }
    portico_ui_scroll_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *first =
        portico_ui_node_first_child(portico_ui_node_first_child(portico_ui_root(ui)));
    float y_after_scroll = portico_ui_node_bounds(first).y;
    OT_EXPECT(y_after_scroll < 0.0f);

    /* frame 3: press on scrollbar thumb (inset from right edge by scrollbar_edge_inset) */
    portico_ui_input in3 = in;
    in3.cursor = (optics_gfx_point){193, 30};
    in3.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in3.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in3);
    portico_ui_size(ui, 0, 80);
    portico_ui_scroll_begin(ui, &(portico_ui_scroll_opts){.box = {.id = "sc"}});
    for (int i = 0; i < 30; i++) {
        char lbl[16];
        snprintf(lbl, sizeof lbl, "line %d", i);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = lbl});
    }
    portico_ui_scroll_end(ui);
    portico_ui_test_end(ui);

    /* frame 4: drag thumb down */
    portico_ui_input in4 = in;
    in4.cursor = (optics_gfx_point){193, 50};
    in4.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in4);
    portico_ui_size(ui, 0, 80);
    portico_ui_scroll_begin(ui, &(portico_ui_scroll_opts){.box = {.id = "sc"}});
    for (int i = 0; i < 30; i++) {
        char lbl[16];
        snprintf(lbl, sizeof lbl, "line %d", i);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = lbl});
    }
    portico_ui_scroll_end(ui);
    portico_ui_test_end(ui);

    first = portico_ui_node_first_child(portico_ui_node_first_child(portico_ui_root(ui)));
    float y_after_drag = portico_ui_node_bounds(first).y;
    OT_EXPECT(y_after_drag < y_after_scroll - 5.0f);

    portico_ui_release(ui);
}

static void test_label_sizes(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Title", .size = 24.0f});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Heading", .size = 18.0f});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Body"});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Large", .size = 28.0f});
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *title = portico_ui_node_first_child(root);
    portico_ui_node *heading = portico_ui_node_next_sibling(title);
    portico_ui_node *body = portico_ui_node_next_sibling(heading);
    portico_ui_node *large = portico_ui_node_next_sibling(body);

    OT_EXPECT(title != nullptr);
    OT_EXPECT(heading != nullptr);
    OT_EXPECT(body != nullptr);
    OT_EXPECT(large != nullptr);

    float t_h = portico_ui_node_bounds(title).h;
    float h_h = portico_ui_node_bounds(heading).h;
    float b_h = portico_ui_node_bounds(body).h;
    float l_h = portico_ui_node_bounds(large).h;

    OT_EXPECT(t_h >= h_h);
    OT_EXPECT(h_h >= b_h);
    OT_EXPECT(l_h > b_h);

    portico_ui_release(ui);
}

static void test_compact_outlined_label_preserves_intrinsic_metrics(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 80}, .dt_seconds = 0.016f};

    portico_ui_style outline = portico_ui_style_init();
    outline.fields = PORTICO_UI_STYLE_OUTLINE_COLOR | PORTICO_UI_STYLE_OUTLINE_WIDTH;
    outline.outline_color = optics_gfx_color_rgba(0, 0, 0, 180);
    outline.outline_width = 0.75f;

    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, nullptr);
    portico_ui_push_id(ui, "plain");
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "12:34", .size = 14.0f});
    portico_ui_pop_id(ui);
    portico_ui_push_id(ui, "outlined");
    portico_ui_push_style(ui, outline);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "12:34", .size = 14.0f});
    portico_ui_pop_style(ui);
    portico_ui_pop_id(ui);
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *plain = portico_ui_node_first_child(row);
    portico_ui_node *outlined = portico_ui_node_next_sibling(plain);
    OT_EXPECT_NEAR(portico_ui_node_bounds(plain).w, portico_ui_node_bounds(outlined).w, 0.01f);
    OT_EXPECT_NEAR(portico_ui_node_bounds(plain).h, portico_ui_node_bounds(outlined).h, 0.01f);
    portico_ui_release(ui);
}

static void test_wrapped_label_respects_width_and_grows_height(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 200}, .dt_seconds = 0.016f};
    portico_ui_theme theme = portico_ui_get_theme(ui);
    float single_line_h =
        portico_ui_text_measure(
            ui, &(portico_ui_text_measure_opts){.utf8 = "Ag", .size_px = theme.font_size})
            .height;

    portico_ui_begin(ui, &in);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.cross = PORTICO_UI_START});
    portico_ui_label(ui,
                     &(portico_ui_label_opts){
                         .text = "Paper account cash 100000 available 100000 equity 100000 and a "
                                 "very-long-token-without-a-natural-break",
                         .box = {.max_width = 120.0f},
                         .wrap = true,
                     });
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "After"});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *column = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *wrapped = portico_ui_node_first_child(column);
    portico_ui_node *after = portico_ui_node_next_sibling(wrapped);
    optics_gfx_rect rw = portico_ui_node_bounds(wrapped);
    optics_gfx_rect ra = portico_ui_node_bounds(after);

    OT_EXPECT_NEAR(rw.w, 120.0f, 0.5f);
    OT_EXPECT(rw.h > single_line_h * 2.0f);
    OT_EXPECT(ra.y >= rw.y + rw.h);
    OT_EXPECT(rw.x + rw.w <= 200.0f);

    portico_ui_release(ui);
}

static void test_label_zero_padding_by_default(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.cross = PORTICO_UI_START});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Tight Label", .size = 14.0f});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *label = portico_ui_node_first_child(row);
    OT_EXPECT(label != nullptr);
    optics_gfx_rect r = portico_ui_node_bounds(label);
    portico_ui_text_metrics m = portico_ui_text_measure(
        ui, &(portico_ui_text_measure_opts){.utf8 = "Tight Label", .size_px = 14.0f});
    OT_EXPECT_NEAR(r.w, m.width, 0.5f);
    OT_EXPECT_NEAR(r.h, m.height, 0.5f);

    portico_ui_release(ui);
}

int main(void) {
    test_scroll_thumb_drag();
    test_label_sizes();
    test_compact_outlined_label_preserves_intrinsic_metrics();
    test_wrapped_label_respects_width_and_grows_height();
    test_label_zero_padding_by_default();
    return OT_REPORT();
}
