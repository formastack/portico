/* test_rich_label.c — labels with styled spans (ADR-0204). CPU-only. */

#include "../../src/render/paint_bounds.h"
#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>
#include <string.h>

static const portico_ui_input IN0 = {.display_size = {400, 300}, .dt_seconds = 0.016f};

static uint32_t count_cmds(const portico_ui_node *n, portico_ui_draw_kind kind) {
    uint32_t c = 0;
    for (uint32_t i = 0; n && i < n->cmd_count; i++)
        c += n->cmds[i].kind == kind;
    return c;
}

static const portico_ui_draw_cmd *text_cmd(const portico_ui_node *n, const char *text) {
    for (uint32_t i = 0; n && i < n->cmd_count; i++)
        if (n->cmds[i].kind == PORTICO_UI_DRAW_TEXT && strcmp(n->cmds[i].text, text) == 0)
            return &n->cmds[i];
    return nullptr;
}

static portico_ui_node *build_one(portico_ui *ui, const portico_ui_label_opts *opts) {
    portico_ui_begin(ui, &IN0);
    portico_ui_label(ui, opts);
    portico_ui_test_end(ui);
    return portico_ui_node_first_child(portico_ui_root(ui));
}

static void test_single_span_matches_plain_label(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const portico_ui_text_span one[] = {{.byte_end = 11}};
    const portico_ui_label_opts cases[] = {
        {.text = "Hello world"},
        {.text = "Hello world", .box = {.width = 180, .height = 64}, .align = PORTICO_UI_CENTER},
        {.text = "Hello world", .box = {.width = 180, .height = 64}, .align = PORTICO_UI_END},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const portico_ui_node *plain = build_one(ui, &cases[i]);
        const optics_gfx_rect plain_rect = portico_ui_node_bounds(plain);
        const portico_ui_draw_cmd *plain_cmd = text_cmd(plain, cases[i].text);
        OT_REQUIRE(plain_cmd);
        const optics_gfx_rect plain_ink = portico_ui__cmd_paint_extent(plain_rect, plain_cmd);

        portico_ui_label_opts spanned = cases[i];
        spanned.spans = one;
        spanned.span_count = 1;
        const portico_ui_node *rich = build_one(ui, &spanned);
        const optics_gfx_rect rich_rect = portico_ui_node_bounds(rich);
        const portico_ui_draw_cmd *rich_cmd = text_cmd(rich, spanned.text);
        OT_REQUIRE(rich_cmd);
        const optics_gfx_rect rich_ink = portico_ui__cmd_paint_extent(rich_rect, rich_cmd);
        OT_EXPECT(rich_rect.w == plain_rect.w);
        OT_EXPECT(rich_rect.h == plain_rect.h);
        OT_EXPECT(rich_ink.x == plain_ink.x);
        OT_EXPECT(rich_ink.y == plain_ink.y);
        OT_EXPECT(rich_ink.w == plain_ink.w);
        OT_EXPECT(rich_ink.h == plain_ink.h);
    }
    portico_ui_release(ui);
}

static void test_runs_carry_their_styles(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const char *text = "use code and bold, italic";
    const portico_ui_text_span spans[] = {
        {.byte_end = 4},
        {.byte_end = 8, .family = PORTICO_UI_TEXT_FAMILY_MONO, .background = 0x40000000u},
        {.byte_end = 13},
        {.byte_end = 17, .weight = 700.0f, .color = 0xFFFF0000u},
        {.byte_end = 19},
        {.byte_end = 25, .italic = true},
    };
    const portico_ui_node *n =
        build_one(ui, &(portico_ui_label_opts){.text = text, .spans = spans, .span_count = 6});
    OT_EXPECT(count_cmds(n, PORTICO_UI_DRAW_TEXT) == 6);
    OT_EXPECT(count_cmds(n, PORTICO_UI_DRAW_RECT) == 1); /* the code chip */
    const portico_ui_draw_cmd *code = text_cmd(n, "code");
    const portico_ui_draw_cmd *bold = text_cmd(n, "bold");
    const portico_ui_draw_cmd *ital = text_cmd(n, "italic");
    const portico_ui_draw_cmd *use = text_cmd(n, "use ");
    OT_EXPECT(code && code->text_family == PORTICO_UI_TEXT_FAMILY_MONO);
    OT_EXPECT(bold && bold->text_weight == 700.0f && bold->color == 0xFFFF0000u);
    OT_EXPECT(ital && ital->text_italic);
    OT_EXPECT(use && code && bold && use->rel.x < code->rel.x && code->rel.x < bold->rel.x);
    OT_EXPECT(use && bold && use->color != bold->color); /* span colour vs foreground */
    portico_ui_release(ui);
}

static void test_spanned_label_wraps(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const char *text = "alpha beta gamma delta epsilon zeta eta theta";
    const portico_ui_text_span spans[] = {
        {.byte_end = 11}, {.byte_end = 22, .weight = 700.0f}, {.byte_end = strlen(text)}};
    const portico_ui_node *one =
        build_one(ui, &(portico_ui_label_opts){.text = text, .spans = spans, .span_count = 3});
    const float single_h = portico_ui_node_bounds(one).h;
    const portico_ui_node *n = build_one(ui, &(portico_ui_label_opts){.box = {.max_width = 120},
                                                                      .text = text,
                                                                      .wrap = true,
                                                                      .spans = spans,
                                                                      .span_count = 3});
    const optics_gfx_rect r = portico_ui_node_bounds(n);
    OT_EXPECT(r.w <= 120.0f);
    OT_EXPECT(r.h > 2.0f * single_h);
    OT_EXPECT(portico_ui_test_overflow(ui) == 0);
    portico_ui_release(ui);
}

static void test_invalid_spans_fall_back_to_plain_text(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const portico_ui_text_span bad[] = {{.byte_end = 2}};
    const portico_ui_node *n =
        build_one(ui, &(portico_ui_label_opts){.text = "abcdef", .spans = bad, .span_count = 1});
    OT_EXPECT(count_cmds(n, PORTICO_UI_DRAW_TEXT) == 1);
    OT_EXPECT(text_cmd(n, "abcdef") != nullptr);
    OT_EXPECT(portico_ui_node_bounds(n).w > 0.0f);
    portico_ui_release(ui);
}

static void test_strikethrough_and_line_gap(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const char *text = "alpha beta gamma delta epsilon zeta eta theta";
    const portico_ui_text_span spans[] = {
        {.byte_end = 11},
        {.byte_end = 22, .strikethrough = true},
        {.byte_end = strlen(text)},
    };
    const portico_ui_node *tight = build_one(ui, &(portico_ui_label_opts){.box = {.max_width = 120},
                                                                          .text = text,
                                                                          .wrap = true,
                                                                          .spans = spans,
                                                                          .span_count = 3});
    const float tight_h = portico_ui_node_bounds(tight).h;
    OT_EXPECT(count_cmds(tight, PORTICO_UI_DRAW_RECT) >= 1u);

    const portico_ui_node *airy = build_one(ui, &(portico_ui_label_opts){.box = {.max_width = 120},
                                                                         .text = text,
                                                                         .wrap = true,
                                                                         .spans = spans,
                                                                         .span_count = 3,
                                                                         .line_gap = 12.0f});
    OT_EXPECT(portico_ui_node_bounds(airy).h > tight_h + 6.0f);
    portico_ui_release(ui);
}

static void test_spanned_label_reflows_in_container(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const char *text = "alpha beta gamma delta epsilon zeta eta theta";
    const portico_ui_text_span spans[] = {
        {.byte_end = 11},
        {.byte_end = 22, .weight = 700.0f},
        {.byte_end = strlen(text)},
    };
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.width = 120.0f}});
    portico_ui_label(
        ui,
        &(portico_ui_label_opts){
            .box = {.id = "flow"}, .text = text, .wrap = true, .spans = spans, .span_count = 3});
    portico_ui_column_end(ui);
    portico_ui_test_end(ui);
    const portico_ui_node *col = portico_ui_node_first_child(portico_ui_root(ui));
    const portico_ui_node *lbl = col ? portico_ui_node_first_child(col) : nullptr;
    OT_REQUIRE(lbl != nullptr);
    const optics_gfx_rect r = portico_ui_node_bounds(lbl);
    OT_EXPECT(r.w <= 120.5f);
    OT_EXPECT(r.h > 40.0f);
    portico_ui_release(ui);
}

static void test_interactive_span_hover_cursor_and_click(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const char *text = "Read the documentation here";
    const portico_ui_text_span spans[] = {
        {.byte_end = 9},
        {.byte_end = 22, .color = 0xFF6090FFu, .interactive = true},
        {.byte_end = strlen(text)},
    };
    uint32_t hovered = UINT32_MAX;
    uint32_t clicked = UINT32_MAX;

    /* Frame 1: establish layout and measure link x-offset. */
    portico_ui_begin(ui, &IN0);
    portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = "para"},
                                                  .text = text,
                                                  .spans = spans,
                                                  .span_count = 3,
                                                  .out_hovered_span = &hovered,
                                                  .out_clicked_span = &clicked});
    portico_ui_test_end(ui);
    const portico_ui_node *n = portico_ui_node_first_child(portico_ui_root(ui));
    const portico_ui_draw_cmd *link_cmd = text_cmd(n, "documentation");
    OT_REQUIRE(link_cmd != nullptr);
    const optics_gfx_rect nb = portico_ui_node_bounds(n);
    const optics_gfx_point on_link = {nb.x + link_cmd->rel.x + 12.0f, nb.y + nb.h * 0.5f};
    const optics_gfx_point on_plain = {nb.x + 4.0f, nb.y + nb.h * 0.5f};

    /* Hover plain span: no interactive hit, default cursor. */
    portico_ui_input in = IN0;
    in.cursor = on_plain;
    portico_ui_begin(ui, &in);
    portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = "para"},
                                                  .text = text,
                                                  .spans = spans,
                                                  .span_count = 3,
                                                  .out_hovered_span = &hovered,
                                                  .out_clicked_span = &clicked});
    portico_ui_test_end(ui);
    OT_EXPECT(hovered == UINT32_MAX);
    OT_EXPECT(clicked == UINT32_MAX);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == PORTICO_UI_CURSOR_DEFAULT);

    /* Press on link span: hovered == 1, pointer cursor, not yet clicked. */
    in = IN0;
    in.cursor = on_link;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = "para"},
                                                  .text = text,
                                                  .spans = spans,
                                                  .span_count = 3,
                                                  .out_hovered_span = &hovered,
                                                  .out_clicked_span = &clicked});
    portico_ui_test_end(ui);
    OT_EXPECT(hovered == 1u);
    OT_EXPECT(clicked == UINT32_MAX);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == PORTICO_UI_CURSOR_POINTER);

    /* Release on link span: clicked == 1. */
    in = IN0;
    in.cursor = on_link;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = "para"},
                                                  .text = text,
                                                  .spans = spans,
                                                  .span_count = 3,
                                                  .out_hovered_span = &hovered,
                                                  .out_clicked_span = &clicked});
    portico_ui_test_end(ui);
    OT_EXPECT(hovered == 1u);
    OT_EXPECT(clicked == 1u);
    portico_ui_release(ui);
}

static void test_max_width_label_reflows_in_narrower_container(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    const char *text = "alpha beta gamma delta epsilon zeta clickable eta theta";
    const portico_ui_text_span spans[] = {
        {.byte_end = 36},
        {.byte_end = 45, .color = 0xFF6090FFu, .interactive = true},
        {.byte_end = strlen(text)},
    };
    uint32_t hovered = UINT32_MAX;
    uint32_t clicked = UINT32_MAX;

    /* Both plain and spanned labels with max_width=500 must reflow when placed
     * inside a narrower 130px column, and interactive spans must hit-test at
     * their reflowed coordinates. */
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.width = 130.0f}});
    portico_ui_label(
        ui, &(portico_ui_label_opts){
                .box = {.id = "plain_narrow", .max_width = 500.0f}, .text = text, .wrap = true});
    portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = "rich_narrow", .max_width = 500.0f},
                                                  .text = text,
                                                  .wrap = true,
                                                  .spans = spans,
                                                  .span_count = 3,
                                                  .out_hovered_span = &hovered,
                                                  .out_clicked_span = &clicked});
    portico_ui_column_end(ui);
    portico_ui_test_end(ui);

    const portico_ui_node *col = portico_ui_node_first_child(portico_ui_root(ui));
    const portico_ui_node *plain = col ? portico_ui_node_first_child(col) : nullptr;
    const portico_ui_node *rich = plain ? portico_ui_node_next_sibling(plain) : nullptr;
    OT_REQUIRE(plain && rich);
    OT_EXPECT(portico_ui_node_bounds(plain).w <= 130.5f);
    OT_EXPECT(portico_ui_node_bounds(plain).h > 45.0f);
    const optics_gfx_rect rb = portico_ui_node_bounds(rich);
    OT_EXPECT(rb.w <= 130.5f);
    OT_EXPECT(rb.h > 45.0f);

    const portico_ui_draw_cmd *link_cmd = text_cmd(rich, "clickable");
    OT_REQUIRE(link_cmd != nullptr);
    OT_EXPECT(link_cmd->rel.y > 16.0f); /* reflowed onto a wrapped line */
    const optics_gfx_point hit_pt = {rb.x + link_cmd->rel.x + 10.0f, rb.y + link_cmd->rel.y + 6.0f};

    portico_ui_input click_in = IN0;
    click_in.cursor = hit_pt;
    click_in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    click_in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    click_in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &click_in);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.width = 130.0f}});
    portico_ui_label(
        ui, &(portico_ui_label_opts){
                .box = {.id = "plain_narrow", .max_width = 500.0f}, .text = text, .wrap = true});
    portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = "rich_narrow", .max_width = 500.0f},
                                                  .text = text,
                                                  .wrap = true,
                                                  .spans = spans,
                                                  .span_count = 3,
                                                  .out_hovered_span = &hovered,
                                                  .out_clicked_span = &clicked});
    portico_ui_column_end(ui);
    portico_ui_test_end(ui);
    OT_EXPECT(hovered == 1u);
    OT_EXPECT(clicked == 1u);
    portico_ui_release(ui);
}

/* Under touch modality, tapping an interactive link span fires click activation
 * without surfacing hover highlight or a pointer cursor hint (ADR-0230). */
static void test_interactive_span_touch_clicks_without_hover(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    static const char text[] = "See the docs for details";
    static const portico_ui_text_span spans[] = {
        {.byte_end = 8},
        {.byte_end = 12, .color = 0xFF3366FFu, .interactive = true},
        {.byte_end = sizeof text - 1},
    };
    uint32_t hovered = 0u;
    uint32_t clicked = 0u;

    portico_ui_begin(ui, &IN0);
    portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = "touch_link"},
                                                  .text = text,
                                                  .spans = spans,
                                                  .span_count = 3,
                                                  .out_hovered_span = &hovered,
                                                  .out_clicked_span = &clicked});
    portico_ui_test_end(ui);

    const portico_ui_node *lbl = portico_ui_node_first_child(portico_ui_root(ui));
    OT_REQUIRE(lbl != nullptr);
    const optics_gfx_rect b = portico_ui_node_bounds(lbl);
    const portico_ui_draw_cmd *link_cmd = text_cmd(lbl, "docs");
    OT_REQUIRE(link_cmd != nullptr);
    const optics_gfx_point hit_pt = {b.x + link_cmd->rel.x + 4.0f, b.y + link_cmd->rel.y + 6.0f};

    portico_ui_input tap = IN0;
    tap.pointer_kind = PORTICO_UI_POINTER_TOUCH;
    tap.cursor = hit_pt;
    tap.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    tap.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &tap);
    portico_ui_response press_r = portico_ui_label(ui, &(portico_ui_label_opts){
                                                           .box = {.id = "touch_link"},
                                                           .text = text,
                                                           .spans = spans,
                                                           .span_count = 3,
                                                           .out_hovered_span = &hovered,
                                                           .out_clicked_span = &clicked,
                                                       });
    portico_ui_test_end(ui);
    OT_EXPECT(hovered == UINT32_MAX);
    OT_EXPECT(!press_r.hovered);
    OT_EXPECT(press_r.pressed);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == PORTICO_UI_CURSOR_DEFAULT);

    tap.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
    tap.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
    tap.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &tap);
    portico_ui_response rel_r = portico_ui_label(ui, &(portico_ui_label_opts){
                                                         .box = {.id = "touch_link"},
                                                         .text = text,
                                                         .spans = spans,
                                                         .span_count = 3,
                                                         .out_hovered_span = &hovered,
                                                         .out_clicked_span = &clicked,
                                                     });
    portico_ui_test_end(ui);
    OT_EXPECT(hovered == UINT32_MAX);
    OT_EXPECT(!rel_r.hovered);
    OT_EXPECT(clicked == 1u);
    OT_EXPECT(rel_r.clicked);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == PORTICO_UI_CURSOR_DEFAULT);

    portico_ui_release(ui);
}

int main(void) {
    test_single_span_matches_plain_label();
    test_runs_carry_their_styles();
    test_spanned_label_wraps();
    test_invalid_spans_fall_back_to_plain_text();
    test_strikethrough_and_line_gap();
    test_spanned_label_reflows_in_container();
    test_interactive_span_hover_cursor_and_click();
    test_max_width_label_reflows_in_narrower_container();
    test_interactive_span_touch_clicks_without_hover();
    return OT_REPORT();
}
