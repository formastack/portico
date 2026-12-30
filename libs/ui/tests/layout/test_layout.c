/* test_layout.c — two-pass flexbox geometry (ADR-0005). CPU-only.
 *
 * Geometry expectations are derived through portico_ui_text_measure rather than
 * hard-coded numbers, so the test passes against any text backend
 * (monospace stub or FT/HB) — what we're checking is that layout sums
 * those measurements correctly, not the exact glyph metrics. */

#include "optics_test.h"
#include "ui_test.h"
#include <math.h>
#include <portico/ui.h>

static float btn_w(portico_ui *ui, const char *s) {
    portico_ui_theme theme = portico_ui_get_theme(ui);
    return portico_ui_text_measure(
               ui, &(portico_ui_text_measure_opts){.utf8 = s, .size_px = theme.font_size})
               .width +
           2.0f * theme.padding;
}
static float btn_h(portico_ui *ui, const char *s) {
    (void)s;
    portico_ui_theme theme = portico_ui_get_theme(ui);
    return theme.font_size + 2.0f * roundf(theme.padding * 0.65f);
}

static void test_row_packs_children(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    float wa = btn_w(ui, "A"), h = btn_h(ui, "A");
    float gap = portico_ui_get_theme(ui).gap;

    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, nullptr);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *row = portico_ui_node_first_child(root);
    OT_EXPECT(row != nullptr);
    portico_ui_node *a = portico_ui_node_first_child(row);
    portico_ui_node *b = a ? portico_ui_node_next_sibling(a) : nullptr;
    OT_EXPECT(a != nullptr);
    OT_EXPECT(b != nullptr);

    optics_gfx_rect ra = portico_ui_node_bounds(a);
    optics_gfx_rect rb = portico_ui_node_bounds(b);
    optics_gfx_rect rr = portico_ui_node_bounds(row);

    OT_EXPECT_NEAR(rr.w, 200.0f, 0.5f); /* row stretched to display */
    OT_EXPECT_NEAR(ra.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(ra.w, wa, 0.5f);
    OT_EXPECT_NEAR(ra.h, h, 0.5f);
    OT_EXPECT_NEAR(rb.x, wa + gap, 0.5f);

    portico_ui_release(ui);
}

static void test_flex_distributes_slack(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    const float wa = btn_w(ui, "WW"), wb = btn_w(ui, "i");
    const float share = (in.display_size.x - wa - wb) * 0.5f;
    OT_REQUIRE(share > 0);
    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.gap = 0,
                                                       .padding = portico_ui_insets_all(0),
                                                       .cross = PORTICO_UI_STRETCH});
    portico_ui_flex(ui, 1.0f);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "WW"});
    portico_ui_flex(ui, 1.0f);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "i"});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *a = portico_ui_node_first_child(row);
    portico_ui_node *b = portico_ui_node_next_sibling(a);

    optics_gfx_rect ra = portico_ui_node_bounds(a);
    optics_gfx_rect rb = portico_ui_node_bounds(b);

    /* Equal weights divide the space left after measuring both labels. */
    OT_EXPECT_NEAR(ra.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(ra.w, wa + share, 0.5f);
    OT_EXPECT_NEAR(rb.x, wa + share, 0.5f);
    OT_EXPECT_NEAR(rb.w, wb + share, 0.5f);

    portico_ui_release(ui);
}

static void test_flex_child_shrinks_between_fixed_siblings(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.gap = 5,
                                                       .padding = portico_ui_insets_all(0),
                                                       .cross = PORTICO_UI_STRETCH});
    portico_ui_size(ui, 40.0f, 0.0f);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "sidebar"});
    portico_ui_flex(ui, 1.0f);
    portico_ui_column_begin(ui, nullptr);
    (void)portico_ui_button(
        ui, &(portico_ui_button_opts){.label = "workspace content with a wide intrinsic size"});
    portico_ui_close(ui);
    portico_ui_size(ui, 50.0f, 0.0f);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "inspector"});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *sidebar = portico_ui_node_first_child(row);
    portico_ui_node *workspace = portico_ui_node_next_sibling(sidebar);
    portico_ui_node *inspector = portico_ui_node_next_sibling(workspace);

    optics_gfx_rect rs = portico_ui_node_bounds(sidebar);
    optics_gfx_rect rw = portico_ui_node_bounds(workspace);
    optics_gfx_rect ri = portico_ui_node_bounds(inspector);

    OT_EXPECT_NEAR(rs.w, 40.0f, 0.5f);
    OT_EXPECT_NEAR(rw.x, 45.0f, 0.5f);
    OT_EXPECT_NEAR(rw.w, 100.0f, 0.5f);
    OT_EXPECT_NEAR(ri.x, 150.0f, 0.5f);
    OT_EXPECT_NEAR(ri.w, 50.0f, 0.5f);
    OT_EXPECT_NEAR(ri.x + ri.w, 200.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_column_stacks_children(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 200}, .dt_seconds = 0.016f};

    float h = btn_h(ui, "A");
    float gap = portico_ui_get_theme(ui).gap;

    portico_ui_begin(ui, &in);
    (void)portico_ui_button(
        ui, &(portico_ui_button_opts){.label = "A"}); /* direct children of the root column */
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *a = portico_ui_node_first_child(root);
    portico_ui_node *b = portico_ui_node_next_sibling(a);

    optics_gfx_rect ra = portico_ui_node_bounds(a);
    optics_gfx_rect rb = portico_ui_node_bounds(b);

    OT_EXPECT_NEAR(ra.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(rb.y, h + gap, 0.5f);
    OT_EXPECT_NEAR(ra.w, 200.0f, 0.5f); /* stretched across */

    portico_ui_release(ui);
}

/* portico_ui_flex(...) must apply to the *next node whether it is a widget OR a
 * container* (header contract). A terse portico_ui_row_begin/portico_ui_column_begin used to drop
 * the pending flex, collapsing to content height — so a flexed strip could not fill its parent
 * (e.g. a bottom-pinned settings button never reached the bottom edge). */
static void test_flex_applies_to_terse_container(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 300}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_flex(ui, 1.0f); /* should stretch the row to fill the column */
    portico_ui_row_begin(ui, nullptr);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    OT_EXPECT(row != nullptr);
    optics_gfx_rect rr = portico_ui_node_bounds(row);
    OT_EXPECT_NEAR(rr.h, 300.0f, 0.5f); /* grew to the full display height */

    portico_ui_release(ui);
}

static void test_container_width_constraints_bound_intrinsic_size(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {500, 100}, .dt_seconds = 0.016f};
    const float pad = 8.0f;
    const float natural = btn_w(ui, "natural") + 2.0f * pad;

    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.gap = 5.0f, .cross = PORTICO_UI_STRETCH});
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.min_width = 90.0f},
                                                          .padding = portico_ui_insets_all(pad)});
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_close(ui);
    portico_ui_column_begin(
        ui, &(portico_ui_layout_opts){.box = {.min_width = 20.0f, .max_width = 240.0f},
                                      .padding = portico_ui_insets_all(pad)});
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "natural"});
    portico_ui_close(ui);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.max_width = 100.0f},
                                                          .padding = portico_ui_insets_all(pad)});
    (void)portico_ui_button(ui,
                            &(portico_ui_button_opts){
                                .label = "content that is intentionally much wider than the cap"});
    portico_ui_close(ui);
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *minimum = portico_ui_node_first_child(row);
    portico_ui_node *intrinsic = portico_ui_node_next_sibling(minimum);
    portico_ui_node *maximum = portico_ui_node_next_sibling(intrinsic);
    OT_EXPECT_NEAR(portico_ui_node_bounds(minimum).w, 90.0f, 0.5f);
    OT_EXPECT_NEAR(portico_ui_node_bounds(intrinsic).w, natural, 0.5f);
    OT_EXPECT_NEAR(portico_ui_node_bounds(maximum).w, 100.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_flex_redistributes_space_after_max_width(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 100}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.cross = PORTICO_UI_STRETCH});
    portico_ui_column_begin(ui,
                            &(portico_ui_layout_opts){.box = {.flex = 1.0f, .max_width = 100.0f}});
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_close(ui);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.flex = 1.0f}});
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_close(ui);
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *capped = portico_ui_node_first_child(row);
    portico_ui_node *remainder = portico_ui_node_next_sibling(capped);
    OT_EXPECT_NEAR(portico_ui_node_bounds(capped).w, 100.0f, 0.5f);
    OT_EXPECT_NEAR(portico_ui_node_bounds(remainder).w, 200.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_flex_respects_min_width_while_shrinking(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {100, 100}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.cross = PORTICO_UI_STRETCH});
    portico_ui_column_begin(
        ui, &(portico_ui_layout_opts){.box = {.flex = 1.0f, .width = 100.0f, .min_width = 80.0f}});
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_close(ui);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.flex = 1.0f, .width = 100.0f}});
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_close(ui);
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *floored = portico_ui_node_first_child(row);
    portico_ui_node *remainder = portico_ui_node_next_sibling(floored);
    OT_EXPECT_NEAR(portico_ui_node_bounds(floored).w, 80.0f, 0.5f);
    OT_EXPECT_NEAR(portico_ui_node_bounds(remainder).w, 20.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_grid_uniform_tracks(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 200}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_grid_begin(
        ui, &(portico_ui_grid_opts){.columns = 3, .col_gap = 0, .row_gap = 0, .row_height = 40.0f});
    portico_ui_response b0 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "0"});
    portico_ui_response b1 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "1"});
    portico_ui_response b2 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "2"});
    portico_ui_grid_end(ui);
    portico_ui_test_end(ui);

    optics_gfx_rect r0 = portico_ui_node_bounds(portico_ui_find(ui, b0.id));
    optics_gfx_rect r1 = portico_ui_node_bounds(portico_ui_find(ui, b1.id));
    optics_gfx_rect r2 = portico_ui_node_bounds(portico_ui_find(ui, b2.id));

    OT_EXPECT_NEAR(r0.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r0.w, 100.0f, 0.5f);
    OT_EXPECT_NEAR(r1.x, 100.0f, 0.5f);
    OT_EXPECT_NEAR(r1.w, 100.0f, 0.5f);
    OT_EXPECT_NEAR(r2.x, 200.0f, 0.5f);
    OT_EXPECT_NEAR(r2.w, 100.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_grid_column_span(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {320, 200}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_grid_begin(
        ui, &(portico_ui_grid_opts){
                .columns = 3, .col_gap = 10.0f, .row_gap = 10.0f, .row_height = 40.0f});
    portico_ui_response ba =
        portico_ui_button(ui, &(portico_ui_button_opts){.box = {.col_span = 2}, .label = "A"});
    portico_ui_response bb =
        portico_ui_button(ui, &(portico_ui_button_opts){.box = {.col_span = 1}, .label = "B"});
    portico_ui_grid_end(ui);
    portico_ui_test_end(ui);

    optics_gfx_rect ra = portico_ui_node_bounds(portico_ui_find(ui, ba.id));
    optics_gfx_rect rb = portico_ui_node_bounds(portico_ui_find(ui, bb.id));

    OT_EXPECT_NEAR(ra.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(ra.w, 210.0f, 0.5f);
    OT_EXPECT_NEAR(rb.x, 220.0f, 0.5f);
    OT_EXPECT_NEAR(rb.w, 100.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_grid_row_span_and_bento_packing(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 300}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_grid_begin(ui,
                          &(portico_ui_grid_opts){
                              .columns = 3, .col_gap = 0.0f, .row_gap = 0.0f, .row_height = 50.0f});
    portico_ui_response ba = portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.col_span = 2, .row_span = 1}, .label = "A"});
    portico_ui_response bb = portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.col_span = 1, .row_span = 2}, .label = "B"});
    portico_ui_response bc = portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.col_span = 1, .row_span = 1}, .label = "C"});
    portico_ui_response bd = portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.col_span = 1, .row_span = 1}, .label = "D"});
    portico_ui_grid_end(ui);
    portico_ui_test_end(ui);

    optics_gfx_rect ra = portico_ui_node_bounds(portico_ui_find(ui, ba.id));
    optics_gfx_rect rb = portico_ui_node_bounds(portico_ui_find(ui, bb.id));
    optics_gfx_rect rc = portico_ui_node_bounds(portico_ui_find(ui, bc.id));
    optics_gfx_rect rd = portico_ui_node_bounds(portico_ui_find(ui, bd.id));

    OT_EXPECT_NEAR(ra.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(ra.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(ra.w, 200.0f, 0.5f);
    OT_EXPECT_NEAR(ra.h, 50.0f, 0.5f);

    OT_EXPECT_NEAR(rb.x, 200.0f, 0.5f);
    OT_EXPECT_NEAR(rb.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(rb.w, 100.0f, 0.5f);
    OT_EXPECT_NEAR(rb.h, 100.0f, 0.5f);

    OT_EXPECT_NEAR(rc.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(rc.y, 50.0f, 0.5f);
    OT_EXPECT_NEAR(rc.w, 100.0f, 0.5f);
    OT_EXPECT_NEAR(rc.h, 50.0f, 0.5f);

    OT_EXPECT_NEAR(rd.x, 100.0f, 0.5f);
    OT_EXPECT_NEAR(rd.y, 50.0f, 0.5f);
    OT_EXPECT_NEAR(rd.w, 100.0f, 0.5f);
    OT_EXPECT_NEAR(rd.h, 50.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_grid_explicit_coordinates(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 200}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_grid_begin(ui,
                          &(portico_ui_grid_opts){
                              .columns = 3, .col_gap = 0.0f, .row_gap = 0.0f, .row_height = 40.0f});
    portico_ui_response ba = portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.grid_col = 3, .grid_row = 1}, .label = "A"});
    portico_ui_response bb = portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_response bc = portico_ui_button(ui, &(portico_ui_button_opts){.label = "C"});
    portico_ui_grid_end(ui);
    portico_ui_test_end(ui);

    optics_gfx_rect ra = portico_ui_node_bounds(portico_ui_find(ui, ba.id));
    optics_gfx_rect rb = portico_ui_node_bounds(portico_ui_find(ui, bb.id));
    optics_gfx_rect rc = portico_ui_node_bounds(portico_ui_find(ui, bc.id));

    OT_EXPECT_NEAR(ra.x, 200.0f, 0.5f);
    OT_EXPECT_NEAR(rb.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(rc.x, 100.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_nested_1d_flex_inside_2d_grid(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 200}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_grid_begin(ui,
                          &(portico_ui_grid_opts){
                              .columns = 2, .col_gap = 0.0f, .row_gap = 0.0f, .row_height = 80.0f});
    portico_ui_column_begin(ui,
                            &(portico_ui_layout_opts){.gap = 10.0f, .cross = PORTICO_UI_STRETCH});
    portico_ui_response b0 =
        portico_ui_button(ui, &(portico_ui_button_opts){.box = {.height = 30.0f}, .label = "Top"});
    portico_ui_response b1 =
        portico_ui_button(ui, &(portico_ui_button_opts){.box = {.height = 30.0f}, .label = "Btm"});
    portico_ui_column_end(ui);

    portico_ui_response b2 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "Right"});
    portico_ui_grid_end(ui);
    portico_ui_test_end(ui);

    optics_gfx_rect r0 = portico_ui_node_bounds(portico_ui_find(ui, b0.id));
    optics_gfx_rect r1 = portico_ui_node_bounds(portico_ui_find(ui, b1.id));
    optics_gfx_rect r2 = portico_ui_node_bounds(portico_ui_find(ui, b2.id));

    OT_EXPECT_NEAR(r0.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r0.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r0.w, 150.0f, 0.5f);
    OT_EXPECT_NEAR(r0.h, 30.0f, 0.5f);

    OT_EXPECT_NEAR(r1.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r1.y, 40.0f, 0.5f);
    OT_EXPECT_NEAR(r1.w, 150.0f, 0.5f);
    OT_EXPECT_NEAR(r1.h, 30.0f, 0.5f);

    OT_EXPECT_NEAR(r2.x, 150.0f, 0.5f);
    OT_EXPECT_NEAR(r2.w, 150.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_nested_2d_grid_inside_1d_column(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {200, 300}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_response h = portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.height = 40.0f}, .label = "Header"});
    portico_ui_grid_begin(ui,
                          &(portico_ui_grid_opts){
                              .columns = 2, .col_gap = 0.0f, .row_gap = 0.0f, .row_height = 30.0f});
    portico_ui_response g0 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "G0"});
    portico_ui_response g1 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "G1"});
    portico_ui_response g2 =
        portico_ui_button(ui, &(portico_ui_button_opts){.box = {.col_span = 2}, .label = "G2"});
    portico_ui_grid_end(ui);
    portico_ui_response f = portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.height = 40.0f}, .label = "Footer"});
    portico_ui_test_end(ui);

    optics_gfx_rect rh = portico_ui_node_bounds(portico_ui_find(ui, h.id));
    optics_gfx_rect rg0 = portico_ui_node_bounds(portico_ui_find(ui, g0.id));
    optics_gfx_rect rg1 = portico_ui_node_bounds(portico_ui_find(ui, g1.id));
    optics_gfx_rect rg2 = portico_ui_node_bounds(portico_ui_find(ui, g2.id));
    optics_gfx_rect rf = portico_ui_node_bounds(portico_ui_find(ui, f.id));

    OT_EXPECT_NEAR(rh.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(rh.h, 40.0f, 0.5f);

    float theme_gap = portico_ui_get_theme(ui).gap;
    float grid_top = 40.0f + theme_gap;
    OT_EXPECT_NEAR(rg0.y, grid_top, 0.5f);
    OT_EXPECT_NEAR(rg0.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(rg0.w, 100.0f, 0.5f);

    OT_EXPECT_NEAR(rg1.y, grid_top, 0.5f);
    OT_EXPECT_NEAR(rg1.x, 100.0f, 0.5f);
    OT_EXPECT_NEAR(rg1.w, 100.0f, 0.5f);

    OT_EXPECT_NEAR(rg2.y, grid_top + 30.0f, 0.5f);
    OT_EXPECT_NEAR(rg2.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(rg2.w, 200.0f, 0.5f);

    OT_EXPECT_NEAR(rf.y, grid_top + 60.0f + theme_gap, 0.5f);

    portico_ui_release(ui);
}

static void test_grid_positional_hints(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 200}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_grid_begin(ui,
                          &(portico_ui_grid_opts){
                              .columns = 3, .col_gap = 0.0f, .row_gap = 0.0f, .row_height = 40.0f});

    portico_ui_col_span(ui, 2);
    portico_ui_response b0 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "HintSpan2"});

    portico_ui_response b1 = portico_ui_button(ui, &(portico_ui_button_opts){.label = "Col3"});

    portico_ui_grid_end(ui);
    portico_ui_test_end(ui);

    optics_gfx_rect r0 = portico_ui_node_bounds(portico_ui_find(ui, b0.id));
    optics_gfx_rect r1 = portico_ui_node_bounds(portico_ui_find(ui, b1.id));

    OT_EXPECT_NEAR(r0.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r0.w, 200.0f, 0.5f);
    OT_EXPECT_NEAR(r1.x, 200.0f, 0.5f);
    OT_EXPECT_NEAR(r1.w, 100.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_flow_wrap_layout(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};

    /* Wrap container: fixed width 200, pad 0, gap 10, row_gap 12.
     * Buttons: fixed width 80, height 30.
     * Item 0: x=0, y=0.
     * Item 1: x=90, y=0. (80 + 10 = 90. Next item would be 90 + 80 + 10 = 180 + 80 > 200, breaks!)
     * Item 2: x=0, y=42 (30 + 12 = 42).
     */
    portico_ui_begin(ui, &in);
    portico_ui_wrap_begin(ui, &(portico_ui_layout_opts){
                                  .box = {.id = "wrap_box", .width = 200.0f},
                                  .gap = 10.0f,
                                  .row_gap = 12.0f,
                                  .padding = portico_ui_insets_all(0.0f),
                              });
    portico_ui_button(ui, &(portico_ui_button_opts){
                              .box = {.id = "b0", .width = 80.0f, .height = 30.0f}, .label = "0"});
    portico_ui_button(ui, &(portico_ui_button_opts){
                              .box = {.id = "b1", .width = 80.0f, .height = 30.0f}, .label = "1"});
    portico_ui_button(ui, &(portico_ui_button_opts){
                              .box = {.id = "b2", .width = 80.0f, .height = 30.0f}, .label = "2"});
    portico_ui_wrap_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *wrap_node = portico_ui_node_first_child(root);
    OT_EXPECT(wrap_node != nullptr);
    portico_ui_node *n0 = portico_ui_node_first_child(wrap_node);
    portico_ui_node *n1 = n0 ? portico_ui_node_next_sibling(n0) : nullptr;
    portico_ui_node *n2 = n1 ? portico_ui_node_next_sibling(n1) : nullptr;

    OT_EXPECT(n0 != nullptr);
    OT_EXPECT(n1 != nullptr);
    OT_EXPECT(n2 != nullptr);

    optics_gfx_rect r0 = portico_ui_node_bounds(n0);
    optics_gfx_rect r1 = portico_ui_node_bounds(n1);
    optics_gfx_rect r2 = portico_ui_node_bounds(n2);

    OT_EXPECT_NEAR(r0.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r0.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r1.x, 90.0f, 0.5f);
    OT_EXPECT_NEAR(r1.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r2.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r2.y, 42.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_wrap_row_measures_all_its_lines(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 300}, .dt_seconds = 0.016f};

    /* The reported bug: a wrap row with NO fixed width takes the width the
     * column stretches it to, which only exists after measure. It used to be
     * measured as one line, so the row grew in arrange while its siblings kept
     * the one-line offset and overlapped it. Four 120x30 children in a 300px
     * column wrap into two lines of two. */
    portico_ui_begin(ui, &in);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){
                                    .box = {.id = "col"},
                                    .gap = 8.0f,
                                    .cross = PORTICO_UI_STRETCH,
                                });
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){
                                 .box = {.id = "wrap_row"},
                                 .gap = 6.0f,
                                 .row_gap = 4.0f,
                                 .wrap = true,
                             });
    for (uint32_t i = 0; i < 4; i++) {
        char id[8] = {'c', (char)('0' + i), 0};
        portico_ui_button(ui, &(portico_ui_button_opts){
                                  .box = {.id = id, .width = 120.0f, .height = 30.0f},
                                  .label = "x",
                              });
    }
    portico_ui_row_end(ui);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.box = {.id = "after", .height = 20.0f}});
    portico_ui_row_end(ui);
    portico_ui_column_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *col = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *wrap = portico_ui_node_first_child(col);
    portico_ui_node *after = wrap ? portico_ui_node_next_sibling(wrap) : nullptr;
    OT_REQUIRE(col && wrap && after);

    const optics_gfx_rect wr = portico_ui_node_bounds(wrap);
    const optics_gfx_rect ar = portico_ui_node_bounds(after);
    /* Two lines of 30 plus one 4px row gap. Settled in the same frame: the
     * solve re-passes before anything paints, so there is no one-frame lag. */
    OT_EXPECT_NEAR(wr.h, 64.0f, 0.5f);
    OT_EXPECT_NEAR(ar.y, 72.0f, 0.5f);     /* 64 + column gap 8 */
    OT_EXPECT(ar.y >= wr.y + wr.h - 0.5f); /* the actual overlap assertion */
    /* The column's own auto height includes both lines. */
    OT_EXPECT_NEAR(portico_ui_node_bounds(col).h, 92.0f, 0.5f); /* 64 + 8 + 20 */

    /* Line 2 starts back at the row's left edge, under line 1. */
    portico_ui_node *child[4] = {};
    portico_ui_node *c = portico_ui_node_first_child(wrap);
    for (uint32_t i = 0; i < 4 && c; i++) {
        child[i] = c;
        c = portico_ui_node_next_sibling(c);
    }
    OT_REQUIRE(child[3] != nullptr);
    OT_EXPECT_NEAR(portico_ui_node_bounds(child[1]).x, 126.0f, 0.5f); /* 120 + gap 6 */
    OT_EXPECT_NEAR(portico_ui_node_bounds(child[2]).x, wr.x, 0.5f);
    OT_EXPECT_NEAR(portico_ui_node_bounds(child[2]).y, 34.0f, 0.5f); /* 30 + row gap 4 */

    portico_ui_release(ui);
}

static void test_wrap_row_that_fits_stays_one_line(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {300, 300}, .dt_seconds = 0.016f};

    /* Same shape, but the content fits: the row must stay one line high and the
     * sibling must not be pushed down (the re-solve is a no-op here). */
    portico_ui_begin(ui, &in);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){
                                    .box = {.id = "col2"},
                                    .gap = 8.0f,
                                    .cross = PORTICO_UI_STRETCH,
                                });
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){
                                 .box = {.id = "fit_row"},
                                 .gap = 6.0f,
                                 .wrap = true,
                             });
    portico_ui_button(ui, &(portico_ui_button_opts){
                              .box = {.id = "f0", .width = 60.0f, .height = 30.0f}, .label = "a"});
    portico_ui_button(ui, &(portico_ui_button_opts){
                              .box = {.id = "f1", .width = 60.0f, .height = 30.0f}, .label = "b"});
    portico_ui_row_end(ui);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.box = {.id = "after2", .height = 20.0f}});
    portico_ui_row_end(ui);
    portico_ui_column_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *col = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *wrap = portico_ui_node_first_child(col);
    portico_ui_node *after = wrap ? portico_ui_node_next_sibling(wrap) : nullptr;
    OT_REQUIRE(wrap && after);
    OT_EXPECT_NEAR(portico_ui_node_bounds(wrap).h, 30.0f, 0.5f);
    OT_EXPECT_NEAR(portico_ui_node_bounds(after).y, 38.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_wrap_row_contains_its_lines_in_scroll(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};

    /* The hardest case for the re-solve: the wrap row lives in a scroll area
     * whose gutter appears *because* the row got taller, which narrows the row
     * and can change the wrap again. It must settle inside the frame, and the
     * row it settles on must contain every line it laid out. */
    portico_ui_begin(ui, &in);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){
                                    .box = {.id = "sc", .width = 200.0f, .height = 80.0f},
                                    .cross = PORTICO_UI_STRETCH,
                                });
    portico_ui_scroll_begin(ui, &(portico_ui_scroll_opts){.box = {.id = "scroll"}});
    portico_ui_wrap_begin(ui, &(portico_ui_layout_opts){.gap = 6.0f, .row_gap = 4.0f});
    for (uint32_t i = 0; i < 9; i++) {
        char id[8] = {'c', (char)('0' + i), 0};
        portico_ui_button(ui, &(portico_ui_button_opts){
                                  .box = {.id = id, .width = 70.0f, .height = 20.0f},
                                  .label = "x",
                              });
    }
    portico_ui_wrap_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *column = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *scroll = column ? portico_ui_node_first_child(column) : nullptr;
    portico_ui_node *wrap = scroll ? portico_ui_node_first_child(scroll) : nullptr;
    OT_REQUIRE(wrap != nullptr);

    const optics_gfx_rect wr = portico_ui_node_bounds(wrap);
    const optics_gfx_rect sr = portico_ui_node_bounds(scroll);
    OT_EXPECT(wr.h > sr.h); /* the content really overflows the viewport */

    int lines = 0;
    float previous_y = -1.0f;
    float last_bottom = wr.y;
    for (portico_ui_node *c = portico_ui_node_first_child(wrap); c;
         c = portico_ui_node_next_sibling(c)) {
        const optics_gfx_rect cr = portico_ui_node_bounds(c);
        OT_EXPECT(cr.y >= wr.y - 0.5f);
        OT_EXPECT(cr.y + cr.h <= wr.y + wr.h + 0.5f); /* inside the row, vertically */
        OT_EXPECT(cr.x >= wr.x - 0.5f);
        OT_EXPECT(cr.x + cr.w <= wr.x + wr.w + 0.5f); /* inside the gutter-reserved width */
        if (cr.y != previous_y) {
            previous_y = cr.y;
            lines++;
        }
        if (cr.y + cr.h > last_bottom)
            last_bottom = cr.y + cr.h;
    }
    OT_EXPECT(lines == 5); /* 2 per line over 9 items, at the width the row ended up with */
    /* The row is exactly its content: nothing under-measured, nothing wasted. */
    OT_EXPECT_NEAR(last_bottom, wr.y + wr.h, 0.5f);

    portico_ui_release(ui);
}

static void test_wrap_row_clamps_oversized_intrinsic_child(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_wrap_begin(
        ui, &(portico_ui_layout_opts){.box = {.id = "narrow_wrap", .width = 160.0f}, .gap = 6.0f});
    portico_ui_label(
        ui, &(portico_ui_label_opts){
                .box = {.id = "long_ellip"},
                .text = "A very long single-line label that exceeds one hundred sixty pixels",
                .overflow = PORTICO_UI_TEXT_OVERFLOW_ELLIPSIS,
            });
    portico_ui_label(
        ui, &(portico_ui_label_opts){
                .box = {.id = "long_wrap"},
                .text = "A wrapping paragraph inside a narrow wrap container must reflow cleanly",
                .wrap = true,
            });
    portico_ui_wrap_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *wrap = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *ellip = wrap ? portico_ui_node_first_child(wrap) : nullptr;
    portico_ui_node *para = ellip ? portico_ui_node_next_sibling(ellip) : nullptr;
    OT_REQUIRE(wrap && ellip && para);
    const optics_gfx_rect wr = portico_ui_node_bounds(wrap);
    const optics_gfx_rect er = portico_ui_node_bounds(ellip);
    const optics_gfx_rect pr = portico_ui_node_bounds(para);
    OT_EXPECT(er.w <= wr.w + 0.5f);
    OT_EXPECT(pr.w <= wr.w + 0.5f);
    OT_EXPECT(pr.h > 30.0f);
    OT_EXPECT(pr.y + pr.h <= wr.y + wr.h + 0.5f);

    portico_ui_release(ui);
}

static void test_stack_layering_layout(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};

    /* Stack container: width 100, height 100.
     * Base card: 100 x 100.
     * Top-right badge: 24 x 24 with align = PORTICO_UI_END, cross = PORTICO_UI_START.
     * Expected badge x = 76, y = 0.
     */
    portico_ui_begin(ui, &in);
    portico_ui_stack_begin(ui, &(portico_ui_layout_opts){
                                   .box = {.id = "stack_box", .width = 100.0f, .height = 100.0f},
                                   .padding = portico_ui_insets_all(0.0f),
                               });
    portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.id = "base", .width = 100.0f, .height = 100.0f},
                                      .label = "base"});
    portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "badge",
                                                            .width = 24.0f,
                                                            .height = 24.0f,
                                                            .align = PORTICO_UI_END,
                                                            .cross = PORTICO_UI_START},
                                                    .label = "1"});
    portico_ui_stack_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *stack_node = portico_ui_node_first_child(root);
    OT_EXPECT(stack_node != nullptr);
    portico_ui_node *n_base = portico_ui_node_first_child(stack_node);
    portico_ui_node *n_badge = n_base ? portico_ui_node_next_sibling(n_base) : nullptr;

    OT_EXPECT(n_base != nullptr);
    OT_EXPECT(n_badge != nullptr);

    optics_gfx_rect r_base = portico_ui_node_bounds(n_base);
    optics_gfx_rect r_badge = portico_ui_node_bounds(n_badge);

    OT_EXPECT_NEAR(r_base.x, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r_base.y, 0.0f, 0.5f);
    OT_EXPECT_NEAR(r_badge.x, 76.0f, 0.5f);
    OT_EXPECT_NEAR(r_badge.y, 0.0f, 0.5f);

    portico_ui_release(ui);
}

static void test_asymmetric_insets_and_edges(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};

    portico_ui_begin(ui, &in);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){
                                    .box = {.id = "card", .width = 200.0f, .height = 100.0f},
                                    .padding = portico_ui_insets_trbl(10.0f, 20.0f, 30.0f, 40.0f),
                                    .cross = PORTICO_UI_STRETCH,
                                    .bg = optics_gfx_color_rgba(30, 30, 36, 255),
                                    .border = optics_gfx_color_rgba(80, 80, 90, 255),
                                    .border_width = 1.0f,
                                    .border_edges = PORTICO_UI_EDGE_RIGHT | PORTICO_UI_EDGE_BOTTOM,
                                    .shadow = {.offset_y = 4.0f,
                                               .blur = 10.0f,
                                               .color = optics_gfx_color_rgba(0, 0, 0, 64)},
                                });
    portico_ui_button(
        ui, &(portico_ui_button_opts){.box = {.id = "child", .height = 24.0f}, .label = "OK"});
    portico_ui_column_end(ui);
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *card = portico_ui_node_first_child(root);
    OT_REQUIRE(card != nullptr);
    portico_ui_node *child = portico_ui_node_first_child(card);
    OT_REQUIRE(child != nullptr);

    optics_gfx_rect rc = portico_ui_node_bounds(child);
    OT_EXPECT_NEAR(rc.x, 40.0f, 0.5f);
    OT_EXPECT_NEAR(rc.y, 10.0f, 0.5f);
    OT_EXPECT_NEAR(rc.w, 140.0f, 0.5f); /* 200 - left(40) - right(20) */
    OT_EXPECT_NEAR(rc.h, 24.0f, 0.5f);

    /* Ensure snapshot creation succeeds with shadow + selective border edges. */
    portico_ui_scene_snapshot *snap = nullptr;
    OT_EXPECT(portico_ui_snapshot_create(ui, &snap) == OPTICS_GFX_OK);
    OT_REQUIRE(snap != nullptr);
    portico_ui_snapshot_release(snap);

    portico_ui_release(ui);
}

static void test_text_overflow_ellipsis(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};

    const char *long_title = "This is a very long document title that must truncate cleanly";
    portico_ui_begin(ui, &in);
    portico_ui_label(ui, &(portico_ui_label_opts){
                             .box = {.id = "ell_lbl", .width = 80.0f},
                             .text = long_title,
                             .overflow = PORTICO_UI_TEXT_OVERFLOW_ELLIPSIS,
                         });
    portico_ui_selectable(ui, &(portico_ui_selectable_opts){
                                  .box = {.id = "ell_sel", .width = 80.0f, .height = 28.0f},
                                  .label = long_title,
                                  .overflow = PORTICO_UI_TEXT_OVERFLOW_ELLIPSIS,
                              });
    portico_ui_test_end(ui);

    portico_ui_scene_snapshot *snap = nullptr;
    OT_EXPECT(portico_ui_snapshot_create(ui, &snap) == OPTICS_GFX_OK);
    OT_REQUIRE(snap != nullptr);
    portico_ui_snapshot_release(snap);

    portico_ui_release(ui);
}

static void test_viewport_layout_and_localized_damage(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    optics_gfx_encoder *enc = nullptr;
    optics_gfx_display_list *dl = nullptr;
    OT_REQUIRE(optics_gfx_encoder_create(&(optics_gfx_encoder_desc){}, &enc) == OPTICS_GFX_OK);
    optics_gfx_geometry g = optics_gfx_geom_rect((optics_gfx_rect){0, 0, 120, 40});
    optics_gfx_brush b = optics_gfx_brush_solid(optics_gfx_color_rgba(80, 140, 240, 255));
    optics_gfx_encoder_draw_geometry(
        enc, &(optics_gfx_encoder_draw_geometry_opts){.geom = &g, .brush = &b});
    OT_REQUIRE(optics_gfx_encoder_finish(enc, &dl) == OPTICS_GFX_OK);
    optics_gfx_encoder_destroy(enc);

    portico_ui_input in = {.display_size = {800, 600}, .dt_seconds = 0.016f};

    /* Frame 1: sidebar (200px) + flex viewport (600px). */
    portico_ui_begin(ui, &in);
    portico_ui_row_begin(
        ui, &(portico_ui_layout_opts){.box = {.flex = 1.0f}, .cross = PORTICO_UI_STRETCH});
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.id = "sb", .width = 200.0f}});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Sidebar"});
    portico_ui_column_end(ui);
    portico_ui_viewport(ui, &(portico_ui_viewport_opts){.box = {.id = "vp", .flex = 1.0f},
                                                        .list = dl,
                                                        .revision = 1,
                                                        .cursor = PORTICO_UI_CURSOR_TEXT,
                                                        .focusable = true});
    portico_ui_row_end(ui);
    portico_ui_end(ui);
    portico_ui_scene_snapshot *s1 = nullptr;
    OT_REQUIRE(portico_ui_snapshot_create(ui, &s1) == OPTICS_GFX_OK);
    OT_REQUIRE(portico_ui_snapshot_activate(ui, s1) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(s1);

    /* Frame 2: same revision -> zero damage, cursor hint over viewport is TEXT. */
    portico_ui_input hover = in;
    hover.cursor = (optics_gfx_point){400.0f, 300.0f};
    portico_ui_begin(ui, &hover);
    portico_ui_row_begin(
        ui, &(portico_ui_layout_opts){.box = {.flex = 1.0f}, .cross = PORTICO_UI_STRETCH});
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.id = "sb", .width = 200.0f}});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Sidebar"});
    portico_ui_column_end(ui);
    portico_ui_response r2 =
        portico_ui_viewport(ui, &(portico_ui_viewport_opts){.box = {.id = "vp", .flex = 1.0f},
                                                            .list = dl,
                                                            .revision = 1,
                                                            .cursor = PORTICO_UI_CURSOR_TEXT,
                                                            .focusable = true});
    portico_ui_row_end(ui);
    portico_ui_end(ui);
    OT_EXPECT(r2.hovered);
    OT_EXPECT_NEAR(r2.rect.x, 200.0f, 1.0f);
    OT_EXPECT_NEAR(r2.rect.w, 600.0f, 1.0f);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == PORTICO_UI_CURSOR_TEXT);
    OT_EXPECT(!portico_ui_frame_needs_repaint(ui));

    /* Frame 3: bump revision -> damage is localized strictly to the viewport rect. */
    portico_ui_begin(ui, &in);
    portico_ui_row_begin(
        ui, &(portico_ui_layout_opts){.box = {.flex = 1.0f}, .cross = PORTICO_UI_STRETCH});
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.id = "sb", .width = 200.0f}});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Sidebar"});
    portico_ui_column_end(ui);
    portico_ui_viewport(ui, &(portico_ui_viewport_opts){.box = {.id = "vp", .flex = 1.0f},
                                                        .list = dl,
                                                        .revision = 2,
                                                        .cursor = PORTICO_UI_CURSOR_TEXT,
                                                        .focusable = true});
    portico_ui_row_end(ui);
    portico_ui_end(ui);
    OT_EXPECT(portico_ui_frame_needs_repaint(ui));
    optics_gfx_rect dmg[8];
    uint32_t nd =
        portico_ui_damage_rects(ui, &(portico_ui_damage_opts){.rects = dmg, .capacity = 8});
    OT_REQUIRE(nd == 1);
    OT_EXPECT_NEAR(dmg[0].x, 200.0f, 1.0f);
    OT_EXPECT_NEAR(dmg[0].w, 600.0f, 1.0f);

    optics_gfx_display_list_release(dl);
    portico_ui_release(ui);
}

int main(void) {
    test_row_packs_children();
    test_flex_distributes_slack();
    test_flex_child_shrinks_between_fixed_siblings();
    test_column_stacks_children();
    test_flex_applies_to_terse_container();
    test_container_width_constraints_bound_intrinsic_size();
    test_flex_redistributes_space_after_max_width();
    test_flex_respects_min_width_while_shrinking();
    test_grid_uniform_tracks();
    test_grid_column_span();
    test_grid_row_span_and_bento_packing();
    test_grid_explicit_coordinates();
    test_nested_1d_flex_inside_2d_grid();
    test_nested_2d_grid_inside_1d_column();
    test_grid_positional_hints();
    test_flow_wrap_layout();
    test_wrap_row_measures_all_its_lines();
    test_wrap_row_that_fits_stays_one_line();
    test_wrap_row_contains_its_lines_in_scroll();
    test_wrap_row_clamps_oversized_intrinsic_child();
    test_stack_layering_layout();
    test_asymmetric_insets_and_edges();
    test_text_overflow_ellipsis();
    test_viewport_layout_and_localized_damage();
    return OT_REPORT();
}
