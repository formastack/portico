/* test_textedit.c — unified single-line and multi-line text input: paste, preedit,
 * committed text, cursor navigation, backspace, delete, multiline newlines,
 * cursor hints, and vertical centering. */

#include "../../src/internal.h"
#include "../../src/render/paint_bounds.h"
#include "optics_test.h"
#include "ui_test.h"
#include <math.h>
#include <portico/ui.h>
#include <stdio.h>
#include <string.h>

static const portico_ui_input IN0 = {.display_size = {400, 200}, .dt_seconds = 0.016f};

static void focus_field(portico_ui *ui, const char *label, char *buf, size_t cap) {
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(ui,
                        &(portico_ui_textedit_opts){.box = {.id = label}, .buf = buf, .cap = cap});
    portico_ui_test_end(ui);
    portico_ui_set_focus(ui, portico_ui_current_id(ui, label));
}

static void focus_area(portico_ui *ui, const char *label, char *buf, size_t cap) {
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = label}, .buf = buf, .cap = cap, .multiline = true});
    portico_ui_test_end(ui);
    portico_ui_set_focus(ui, portico_ui_current_id(ui, label));
}

static void test_insert_ascii(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[32] = {};

    focus_field(ui, "tf", buf, sizeof buf);
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 6});

    portico_ui_input in = IN0;
    strncpy(in.text_utf8, "hello", sizeof in.text_utf8 - 1);
    portico_ui_begin(ui, &in);
    bool changed =
        portico_ui_textedit(
            ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf})
            .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "hello") == 0);

    portico_ui_release(ui);
}

static void test_backspace_and_delete(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[32] = "abc";

    focus_field(ui, "tf", buf, sizeof buf);
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 6});
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 3});

    /* Backspace removes 'c' */
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_BACKSPACE, .pressed = true};
    portico_ui_begin(ui, &in);
    bool changed =
        portico_ui_textedit(
            ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf})
            .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "ab") == 0);

    /* Move caret to 0 and Delete removes 'a' */
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 0});
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_DELETE, .pressed = true};
    portico_ui_begin(ui, &in);
    changed =
        portico_ui_textedit(
            ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf})
            .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "b") == 0);

    portico_ui_release(ui);
}

static void test_cursor_navigation(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[32] = "world";

    focus_field(ui, "tf", buf, sizeof buf);
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 6});
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 5});

    /* Home moves to 0 */
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_HOME, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);

    /* Insert 'a' at 0 */
    in.keys[0] = (portico_ui_key_event){};
    in.key_count = 0;
    strncpy(in.text_utf8, "a", sizeof in.text_utf8 - 1);
    portico_ui_begin(ui, &in);
    bool changed =
        portico_ui_textedit(
            ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf})
            .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "aworld") == 0);

    portico_ui_release(ui);
}

static void test_multiline_enter_inserts_newline(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[64] = "line1";

    focus_area(ui, "ta", buf, sizeof buf);
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "ta", .caret = 5});

    /* Press Enter in multiline */
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_RETURN, .pressed = true};
    portico_ui_begin(ui, &in);
    bool changed = portico_ui_textedit(ui, &(portico_ui_textedit_opts){.box = {.id = "ta"},
                                                                       .buf = buf,
                                                                       .cap = sizeof buf,
                                                                       .multiline = true})
                       .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "line1\n") == 0);

    const optics_gfx_rect after_break = portico_ui_caret_rect(ui);

    /* Add "line2" */
    in.keys[0] = (portico_ui_key_event){};
    in.key_count = 0;
    strncpy(in.text_utf8, "line2", sizeof in.text_utf8 - 1);
    portico_ui_begin(ui, &in);
    changed = portico_ui_textedit(ui, &(portico_ui_textedit_opts){.box = {.id = "ta"},
                                                                  .buf = buf,
                                                                  .cap = sizeof buf,
                                                                  .multiline = true})
                  .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "line1\nline2") == 0);
    /* Return must move the caret to line two in the frame that edits
     * the text. The next frame only advances it horizontally. */
    const optics_gfx_rect after_text = portico_ui_caret_rect(ui);
    OT_EXPECT_NEAR(after_break.y, after_text.y, 0.01f);
    OT_EXPECT(after_text.x > after_break.x);

    portico_ui_release(ui);
}

static void test_multiline_selection_and_copy(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[64] = "hello\nworld";

    focus_area(ui, "ta", buf, sizeof buf);
    portico_ui_textedit_set_selection(
        ui, &(portico_ui_textedit_set_selection_opts){
                .label = "ta", .sel_start = 0, .sel_end = 5}); /* select "hello" */

    /* Backspace deletes selection */
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_BACKSPACE, .pressed = true};
    portico_ui_begin(ui, &in);
    bool changed = portico_ui_textedit(ui, &(portico_ui_textedit_opts){.box = {.id = "ta"},
                                                                       .buf = buf,
                                                                       .cap = sizeof buf,
                                                                       .multiline = true})
                       .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "\nworld") == 0);

    portico_ui_release(ui);
}

static void test_textedit_cursor_hint(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[32] = "search";

    /* Frame 1: render textedit at known position */
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 200.0f, .height = 36.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    /* Frame 2: hover cursor over the textedit */
    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){50.0f, 18.0f};
    portico_ui_begin(ui, &in);
    portico_ui_response r = portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 200.0f, .height = 36.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    OT_EXPECT(r.hovered);
    OT_EXPECT(portico_ui_get_cursor_hint(ui) == PORTICO_UI_CURSOR_TEXT);

    portico_ui_release(ui);
}

static void test_textedit_vertical_centering(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[32] = "centered";

    /* Render textedit with 40px height */
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 200.0f, .height = 40.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_EXPECT(n != nullptr);

    /* Find text draw command and verify vertical centering */
    const portico_ui_draw_cmd *text_cmd = nullptr;
    for (uint32_t i = 0; i < n->cmd_count; i++) {
        if (n->cmds[i].kind == PORTICO_UI_DRAW_TEXT) {
            text_cmd = &n->cmds[i];
            break;
        }
    }
    OT_EXPECT(text_cmd != nullptr);
    /* In a 40px box, text should be centered: (40 - fm.height) * 0.5f */
    OT_EXPECT(text_cmd->rel.y > 0.0f);
    OT_EXPECT(text_cmd->rel.y < 20.0f);

    portico_ui_release(ui);
}

static void test_textedit_caret_coverage(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[32] = "/home/ming";

    focus_field(ui, "tf", buf, sizeof buf);
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 6});

    /* Frame 2: render focused field to emit caret */
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_EXPECT(n != nullptr);

    /* Find caret draw command */
    const portico_ui_draw_cmd *caret_cmd = nullptr;
    for (uint32_t i = 0; i < n->cmd_count; i++) {
        /* Caret is drawn as an integer-pixel PORTICO_UI_DRAW_RECT with width 1.0f */
        if (n->cmds[i].kind == PORTICO_UI_DRAW_RECT && n->cmds[i].rel.w == 1.0f) {
            caret_cmd = &n->cmds[i];
            break;
        }
    }
    OT_EXPECT(caret_cmd != nullptr);
    if (caret_cmd) {
        /* Caret height spans glyph body (>= 14.0f), snapped to pixel grid,
         * sharp corners, and uses foreground ink rather than accent colour. */
        OT_EXPECT(caret_cmd->rel.h >= 14.0f);
        OT_EXPECT_NEAR(caret_cmd->rel.x, roundf(caret_cmd->rel.x), 0.001f);
        OT_EXPECT_NEAR(caret_cmd->rel.y, roundf(caret_cmd->rel.y), 0.001f);
        OT_EXPECT_NEAR(caret_cmd->corner_radii.tl, 0.0f, 0.001f);
        OT_EXPECT(caret_cmd->color == portico_ui_get_theme(ui).color_fg);
    }

    /* A fractional advance at a mixed-script boundary must not drag
     * the platform insertion axis onto the painted stroke's left edge. */
    strcpy(buf, "sfa题");
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 3});
    portico_ui_set_scale(ui, 2.0f);
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_REQUIRE(n);
    const optics_gfx_rect axis = portico_ui_caret_rect(ui);
    caret_cmd = nullptr;
    for (uint32_t i = 0; i < n->cmd_count; i++) {
        if (n->cmds[i].kind == PORTICO_UI_DRAW_RECT && n->cmds[i].rel.w == 1.0f)
            caret_cmd = &n->cmds[i];
    }
    OT_REQUIRE(caret_cmd);
    const optics_gfx_rect stroke = caret_cmd->rel;
    OT_EXPECT_NEAR(stroke.x * 2.0f, roundf(stroke.x * 2.0f), 0.001f);
    OT_EXPECT_NEAR(n->prev_rect.x + stroke.x + stroke.w * 0.5f, axis.x, 0.251f);
    portico_ui_release(ui);
}

static void test_textedit_ime_preedit_and_commit(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[64] = "hello ";

    focus_field(ui, "tf", buf, sizeof buf);
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 6});

    /* Frame 1: IME sends preedit "nihao" */
    portico_ui_input in = IN0;
    strncpy(in.preedit_utf8, "nihao", sizeof in.preedit_utf8 - 1);
    in.preedit_cursor = 5;
    in.preedit_sel_lo = 0;
    in.preedit_sel_hi = 5;
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_EXPECT(n != nullptr);
    /* Node must have preedit underline draw command */
    bool found_preedit_underline = false;
    for (uint32_t i = 0; i < n->cmd_count; i++) {
        if (n->cmds[i].kind == PORTICO_UI_DRAW_RECT && n->cmds[i].rel.h == 1.5f &&
            n->cmds[i].rel.w > 0.0f) {
            found_preedit_underline = true;
            break;
        }
    }
    OT_EXPECT(found_preedit_underline);

    /* Frame 2: IME commits "你好" */
    in = IN0;
    strncpy(in.text_utf8, "你好", sizeof in.text_utf8 - 1);
    portico_ui_begin(ui, &in);
    bool changed =
        portico_ui_textedit(
            ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf})
            .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed);
    OT_EXPECT(strcmp(buf, "hello 你好") == 0);

    portico_ui_release(ui);
}

static portico_ui_response ime_frame(portico_ui *ui, const portico_ui_textedit_opts *opts,
                                     const portico_ui_input *in) {
    portico_ui_begin(ui, in);
    const portico_ui_response response = portico_ui_textedit(ui, opts);
    portico_ui_test_end(ui);
    return response;
}

/* Committing identical bytes must preserve the platform insertion axis,
 * including any scroll needed to reveal a newly wrapped line. */
static void test_composed_geometry(bool multiline, float width, const char *preedit, bool wrap) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    char buf[256] = "你好";
    const portico_ui_textedit_opts opts = {.box = {.id = "ime", .width = width},
                                           .buf = buf,
                                           .cap = sizeof buf,
                                           .multiline = multiline,
                                           .rows = 2};
    ime_frame(ui, &opts, &IN0);
    const portico_ui_id id = portico_ui_current_id(ui, "ime");
    portico_ui_set_focus(ui, id);
    portico_ui_textedit_set_caret(
        ui, &(portico_ui_textedit_set_caret_opts){.label = "ime", .caret = (uint32_t)strlen(buf)});
    portico_ui_input in = IN0;
    strcpy(in.preedit_utf8, preedit);
    in.preedit_sel_hi = in.preedit_cursor = (uint32_t)strlen(preedit);
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    const optics_gfx_rect before = portico_ui_caret_rect(ui);
    OT_EXPECT_STR_EQ(buf, "你好");
    const portico_ui_text_context context = portico_ui_text_context_get(ui);
    OT_EXPECT_STR_EQ(context.utf8, buf);
    OT_EXPECT(context.cursor == strlen(buf));
    const portico_ui_node *node = portico_ui_find(ui, id);
    OT_REQUIRE(node);
    int base = 0, clause = 0;
    optics_gfx_rect last = {};
    for (uint32_t i = 0; i < node->cmd_count; ++i) {
        const portico_ui_draw_cmd *cmd = &node->cmds[i];
        if (cmd->kind != PORTICO_UI_DRAW_RECT)
            continue;
        if (cmd->rel.h == 1.5f) {
            if (base)
                OT_EXPECT(cmd->rel.y > last.y);
            last = cmd->rel;
            ++base;
        }
        if (cmd->rel.h == 2.5f)
            ++clause;
    }
    OT_EXPECT(base > 0 && clause == base);
    OT_EXPECT(wrap ? base > 1 : base == 1);
    OT_EXPECT_NEAR(node->prev_rect.x + last.x + last.w, before.x, 0.01f);
    OT_EXPECT(node->prev_rect.y + last.y >= before.y &&
              node->prev_rect.y + last.y <= before.y + before.h);
    in = IN0;
    strcpy(in.text_utf8, preedit);
    OT_EXPECT(ime_frame(ui, &opts, &in).changed);
    const optics_gfx_rect after = portico_ui_caret_rect(ui);
    OT_EXPECT_NEAR(before.x, after.x, 0.01f);
    OT_EXPECT_NEAR(before.y, after.y, 0.01f);
    portico_ui_release(ui);
}

/* The committed Hebrew suffix appears between the Latin prefix and the
 * first Hebrew letter of the preedit. Neither underline may span that gap. */
static void test_composition_bidi_intervals(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    char buf[64] = "\xD7\x91\xD7\x92"; /* bet, gimel */
    const portico_ui_textedit_opts opts = {.box = {.id = "ime"}, .buf = buf, .cap = sizeof buf};
    focus_field(ui, "ime", buf, sizeof buf);
    portico_ui_input in = IN0;
    strcpy(in.preedit_utf8, "abc\xD7\x90"); /* abc, aleph */
    in.preedit_cursor = in.preedit_sel_hi = (uint32_t)strlen(in.preedit_utf8);
    in.preedit_sel_lo = 2;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    const portico_ui_node *node = portico_ui_find(ui, portico_ui_current_id(ui, "ime"));
    OT_REQUIRE(node);
    optics_gfx_rect marks[4] = {};
    int count = 0;
    for (uint32_t i = 0; i < node->cmd_count; ++i) {
        const portico_ui_draw_cmd *cmd = &node->cmds[i];
        if (cmd->kind != PORTICO_UI_DRAW_RECT || (cmd->rel.h != 1.5f && cmd->rel.h != 2.5f))
            continue;
        OT_REQUIRE(count < 4);
        marks[count++] = cmd->rel;
    }
    OT_REQUIRE(count == 4);
    for (int i = 0; i < 4; ++i) {
        OT_EXPECT(marks[i].h == (i < 2 ? 1.5f : 2.5f));
        OT_EXPECT(marks[i].w > 0.0f);
        OT_EXPECT_NEAR(marks[i].y, marks[0].y, 0.01f);
    }
    OT_EXPECT(marks[0].x + marks[0].w < marks[1].x);
    OT_EXPECT(marks[2].x > marks[0].x);
    OT_EXPECT_NEAR(marks[2].x + marks[2].w, marks[0].x + marks[0].w, 0.01f);
    OT_EXPECT_NEAR(marks[3].x, marks[1].x, 0.01f);
    OT_EXPECT_NEAR(marks[3].w, marks[1].w, 0.01f);
    portico_ui_release(ui);
}

static void test_composition_selection(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    char buf[64] = "中old文";
    const portico_ui_textedit_opts opts = {.box = {.id = "ime"}, .buf = buf, .cap = sizeof buf};
    focus_field(ui, "ime", buf, sizeof buf);
    portico_ui_input in = IN0;
    in.ime_selection = true;
    in.ime_cursor = 3;
    in.ime_anchor = 6;
    strcpy(in.preedit_utf8, "a界b");
    in.preedit_cursor = 2; /* inside 界 */
    in.preedit_sel_lo = 1;
    in.preedit_sel_hi = 4;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    const optics_gfx_rect before = portico_ui_caret_rect(ui);
    const portico_ui_text_context context = portico_ui_text_context_get(ui);
    OT_EXPECT_STR_EQ(context.utf8, "中old文");
    OT_EXPECT(context.cursor == 3 && context.selection_anchor == 6);
    const portico_ui_node *node = portico_ui_find(ui, context.field_id);
    OT_REQUIRE(node);
    bool clause = false;
    for (uint32_t i = 0; i < node->cmd_count; ++i) {
        const portico_ui_draw_cmd *cmd = &node->cmds[i];
        if (cmd->kind == PORTICO_UI_DRAW_RECT && cmd->rel.h == 2.5f) {
            OT_EXPECT_NEAR(node->prev_rect.x + cmd->rel.x, before.x, 0.01f);
            clause = true;
        }
    }
    OT_EXPECT(clause);
    /* A click past the visible suffix during composition must not move
     * the replacement range in the committed buffer. */
    in.ime_selection = false;
    in.cursor = (optics_gfx_point){node->prev_rect.x + node->prev_rect.w - 4.0f,
                                   node->prev_rect.y + node->prev_rect.h * 0.5f};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    const portico_ui_text_context pressed = portico_ui_text_context_get(ui);
    OT_EXPECT(pressed.cursor == context.cursor &&
              pressed.selection_anchor == context.selection_anchor);
    OT_EXPECT_NEAR(portico_ui_caret_rect(ui).x, before.x, 0.01f);
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = in.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    OT_EXPECT(!ime_frame(ui, &opts, &IN0).changed);
    OT_EXPECT_STR_EQ(buf, "中old文");
    in = IN0;
    strcpy(in.text_utf8, "a界b");
    in.ime_selection = true;
    in.ime_cursor = in.ime_anchor = 4;
    OT_EXPECT(ime_frame(ui, &opts, &in).changed);
    OT_EXPECT_STR_EQ(buf, "中a界b文");
    OT_EXPECT_NEAR(portico_ui_caret_rect(ui).x, before.x, 0.01f);
    portico_ui_release(ui);
}

static void test_scoped_ime(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
               OPTICS_GFX_OK);
    char buf[32] = "A😀中Z";
    portico_ui_textedit_opts opts = {.box = {.id = "ime"}, .buf = buf, .cap = sizeof buf};
    focus_field(ui, "ime", buf, sizeof buf);
    const portico_ui_id id = portico_ui_current_id(ui, "ime");
    OT_REQUIRE(id);

    /* Selection offsets are byte indices. Neither endpoint may bisect a scalar. */
    portico_ui_input in = IN0;
    in.ime_field_id = id;
    in.ime_selection = true;
    in.ime_cursor = 7;
    in.ime_anchor = 2;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    portico_ui_text_context ctx = portico_ui_text_context_get(ui);
    OT_EXPECT(ctx.field_id == id && !ctx.password && !ctx.multiline);
    OT_EXPECT(ctx.cursor == 5 && ctx.selection_anchor == 1);
    OT_EXPECT(ctx.len == strlen(buf));

    /* Replace the selected emoji, then apply the requested caret to the new text. */
    strcpy(in.text_utf8, "é");
    in.ime_cursor = in.ime_anchor = 4;
    OT_EXPECT(ime_frame(ui, &opts, &in).changed);
    OT_EXPECT_STR_EQ(buf, "Aé中Z");
    ctx = portico_ui_text_context_get(ui);
    OT_EXPECT(ctx.cursor == 3 && ctx.selection_anchor == 3);

    /* A stale batch must neither alter this field nor display its preedit. */
    in.ime_field_id = id + 1;
    in.ime_delete_before = in.ime_delete_after = 1;
    in.ime_cursor = in.ime_anchor = 0;
    strcpy(in.preedit_utf8, "stale");
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_BACKSPACE, .pressed = true};
    in.key_count = 1;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    OT_EXPECT_STR_EQ(buf, "Aé中Z");
    OT_EXPECT(portico_ui_text_context_get(ui).cursor == 3);
    const portico_ui_node *n = portico_ui_find(ui, id);
    OT_REQUIRE(n);
    for (uint32_t i = 0; i < n->cmd_count; ++i)
        if (n->cmds[i].kind == PORTICO_UI_DRAW_TEXT)
            OT_EXPECT_STR_EQ(n->cmds[i].text, buf);

    /* Surrounding deletion includes the full scalars on both sides.
     * A correction and its deletion undo as one operation. */
    in = IN0;
    in.ime_field_id = id;
    in.ime_delete_before = in.ime_delete_after = 1;
    strcpy(in.text_utf8, "界");
    OT_EXPECT(ime_frame(ui, &opts, &in).changed);
    OT_EXPECT_STR_EQ(buf, "A界Z");
    portico_ui_input undo = IN0;
    undo.key_count = 1;
    undo.mods = PORTICO_UI_MOD_CTRL;
    undo.keys[0] = (portico_ui_key_event){.key = 'z', .pressed = true};
    OT_EXPECT(ime_frame(ui, &opts, &undo).changed);
    OT_EXPECT_STR_EQ(buf, "Aé中Z");
    OT_EXPECT(portico_ui_text_context_get(ui).cursor == 3);

    /* A refused replacement leaves the original contents intact. */
    memset(in.text_utf8, 'X', sizeof buf);
    in.ime_selection = true;
    in.ime_cursor = in.ime_anchor = UINT32_MAX;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    OT_EXPECT_STR_EQ(buf, "Aé中Z");
    OT_EXPECT(portico_ui_text_context_get(ui).cursor == 3);
    in.text_utf8[0] = '\0';
    in.ime_delete_before = in.ime_delete_after = 0;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    OT_EXPECT(portico_ui_text_context_get(ui).cursor == strlen(buf));

    opts.readonly = true;
    strcpy(in.text_utf8, "ignored");
    in.ime_delete_before = 1;
    OT_EXPECT(!ime_frame(ui, &opts, &in).changed);
    OT_EXPECT_STR_EQ(buf, "Aé中Z");
    ctx = portico_ui_text_context_get(ui);
    OT_EXPECT(!ctx.field_id && !ctx.utf8 && !ctx.password);
    portico_ui_release(ui);
}

static void test_double_click_selects_word(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[64] = "hello world /path/test";

    /* Frame 1: layout text field at known position */
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 300.0f, .height = 36.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    /* Click 1: single click on "world" (around x = 55px, y = 18px) */
    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){55.0f, 18.0f};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 300.0f, .height = 36.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    /* Release mouse */
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 300.0f, .height = 36.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    /* Click 2 (double-click): click again at the same spot within 400ms */
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 300.0f, .height = 36.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    uint32_t sel_lo = 0, sel_hi = 0;
    OT_EXPECT(portico_ui_textedit_get_selection(
        ui, &(portico_ui_textedit_get_selection_opts){
                .label = "tf", .out_sel_start = &sel_lo, .out_sel_end = &sel_hi}));
    /* "world" is at index 6..11 */
    OT_EXPECT(sel_lo == 6);
    OT_EXPECT(sel_hi == 11);

    /* Click 3 (triple-click): click third time to select entire line */
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .width = 300.0f, .height = 36.0f},
                                        .buf = buf,
                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    OT_EXPECT(portico_ui_textedit_get_selection(
        ui, &(portico_ui_textedit_get_selection_opts){
                .label = "tf", .out_sel_start = &sel_lo, .out_sel_end = &sel_hi}));
    OT_EXPECT(sel_lo == 0);
    OT_EXPECT(sel_hi == (uint32_t)strlen(buf));

    portico_ui_release(ui);
}

static void test_ctrl_arrow_word_navigation(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[64] = "/home/ming/test";

    focus_field(ui, "tf", buf, sizeof buf);

    /* Start at end: cursor = 15 */
    portico_ui_textedit_set_caret(
        ui, &(portico_ui_textedit_set_caret_opts){.label = "tf", .caret = 15});
    uint32_t cur = 0;
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "tf", .out_caret = &cur}));
    OT_EXPECT(cur == 15);

    /* Ctrl+Left moves to start of "test" (11) */
    portico_ui_input in = IN0;
    in.mods = PORTICO_UI_MOD_CTRL;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_LEFT, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "tf", .out_caret = &cur}));
    OT_EXPECT(cur == 11);

    /* Ctrl+Left moves across '/' to start of "ming" (6) */
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "tf", .out_caret = &cur}));
    OT_EXPECT(cur == 6);

    /* Ctrl+Left moves across '/' to start of "home" (1) */
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "tf", .out_caret = &cur}));
    OT_EXPECT(cur == 1);

    /* Ctrl+Left moves to 0 */
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "tf", .out_caret = &cur}));
    OT_EXPECT(cur == 0);

    /* Ctrl+Shift+Right selects "home" (0 to 5) */
    in.mods = PORTICO_UI_MOD_CTRL | PORTICO_UI_MOD_SHIFT;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_RIGHT, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    uint32_t sel_lo = 0, sel_hi = 0;
    OT_EXPECT(portico_ui_textedit_get_selection(
        ui, &(portico_ui_textedit_get_selection_opts){
                .label = "tf", .out_sel_start = &sel_lo, .out_sel_end = &sel_hi}));
    OT_EXPECT(sel_lo == 0);
    OT_EXPECT(sel_hi == 5);

    /* Shift+End selects to end */
    in.mods = PORTICO_UI_MOD_SHIFT;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_END, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_textedit_get_selection(
        ui, &(portico_ui_textedit_get_selection_opts){
                .label = "tf", .out_sel_start = &sel_lo, .out_sel_end = &sel_hi}));
    OT_EXPECT(sel_lo == 0);
    OT_EXPECT(sel_hi == 15);

    /* Shift+Home selects back to 0 */
    in.mods = PORTICO_UI_MOD_SHIFT;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_HOME, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "tf", .out_caret = &cur}));
    OT_EXPECT(cur == 0);

    portico_ui_release(ui);
}

static bool edit_frame(portico_ui *ui, const portico_ui_textedit_opts *opts,
                       const portico_ui_input *input) {
    portico_ui_begin(ui, input);
    const bool changed = portico_ui_textedit(ui, opts).changed;
    portico_ui_test_end(ui);
    return changed;
}

static void test_textedit_undo_redo(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
               OPTICS_GFX_OK);
    char buf[64] = {};
    const portico_ui_textedit_opts opts = {.box = {.id = "tf"}, .buf = buf, .cap = sizeof buf};
    focus_field(ui, "tf", buf, sizeof buf);

    portico_ui_input typing = IN0;
    strcpy(typing.text_utf8, "hello");
    portico_ui_input undo = IN0;
    undo.mods = PORTICO_UI_MOD_CTRL;
    undo.key_count = 1;
    undo.keys[0] = (portico_ui_key_event){.key = 'z', .pressed = true};
    portico_ui_input redo = undo;
    redo.keys[0].key = 'y';
    portico_ui_input shift_redo = undo;
    shift_redo.mods |= PORTICO_UI_MOD_SHIFT;
    portico_ui_input backspace = IN0;
    backspace.key_count = 1;
    backspace.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_BACKSPACE, .pressed = true};

    OT_EXPECT(edit_frame(ui, &opts, &typing));
    OT_EXPECT_STR_EQ(buf, "hello");
    OT_EXPECT(edit_frame(ui, &opts, &undo));
    OT_EXPECT_STR_EQ(buf, "");
    OT_EXPECT(edit_frame(ui, &opts, &redo));
    OT_EXPECT_STR_EQ(buf, "hello");
    OT_EXPECT(edit_frame(ui, &opts, &undo));
    OT_EXPECT_STR_EQ(buf, "");
    OT_EXPECT(edit_frame(ui, &opts, &shift_redo));
    OT_EXPECT_STR_EQ(buf, "hello");
    OT_EXPECT(edit_frame(ui, &opts, &backspace));
    OT_EXPECT_STR_EQ(buf, "hell");
    OT_EXPECT(edit_frame(ui, &opts, &undo));
    OT_EXPECT_STR_EQ(buf, "hello");

    /* The host replaces the value with the same byte length. Replaying
     * the backspace at byte four would split the last character. */
    strcpy(buf, "abcé");
    OT_EXPECT(!edit_frame(ui, &opts, &redo));
    OT_EXPECT_STR_EQ(buf, "abcé");
    OT_EXPECT(!edit_frame(ui, &opts, &undo));
    OT_EXPECT_STR_EQ(buf, "abcé");

    portico_ui_release(ui);
}

/* ---- viewport scroll and containment (ADR-0185) ------------------------- */

#define VW 120.0f
#define VH 32.0f
static const char LONG_TEXT[] = "abcdefghijklmnopqrstuvwxyz0123456789-abcdefghijklmnop";

static portico_ui_response vp_frame(portico_ui *ui, const portico_ui_input *in, char *buf,
                                    size_t cap, bool multiline) {
    portico_ui_begin(ui, in);
    portico_ui_response r = portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){
                .box = {.id = "vp", .width = VW, .height = multiline ? 3.0f * VH : VH},
                .buf = buf,
                .cap = cap,
                .multiline = multiline});
    portico_ui_test_end(ui);
    return r;
}

static portico_ui_node *vp_node(portico_ui *ui) {
    return portico_ui_find(ui, portico_ui_current_id(ui, "vp"));
}

/* The first command of `kind` on the node, or nullptr. */
static const portico_ui_draw_cmd *vp_cmd(const portico_ui_node *n, portico_ui_draw_kind kind) {
    for (uint32_t i = 0; n && i < n->cmd_count; i++)
        if (n->cmds[i].kind == kind)
            return &n->cmds[i];
    return nullptr;
}

static void count_copies(const char *text, size_t len, void *user) {
    (void)text;
    (void)len;
    ++*(unsigned *)user;
}

static void password_frame(portico_ui *ui, const portico_ui_textedit_opts *opts,
                           const portico_ui_input *in, const char *expected) {
    portico_ui_begin(ui, in);
    portico_ui_textedit(ui, opts);
    portico_ui_test_end(ui);
    const portico_ui_node *n = vp_node(ui);
    OT_REQUIRE(n);
    OT_EXPECT(n->semantics.role == PORTICO_UI_ROLE_TEXTFIELD);
    OT_EXPECT_STR_EQ(n->semantics.name, "vp");
    OT_EXPECT(n->semantics.value == nullptr);
    const portico_ui_text_context ctx = portico_ui_text_context_get(ui);
    OT_EXPECT(ctx.password && ctx.field_id == n->id);
    OT_EXPECT(ctx.utf8 == nullptr && !ctx.len && !ctx.cursor && !ctx.selection_anchor);
    OT_REQUIRE(vp_cmd(n, PORTICO_UI_DRAW_TEXT));
    for (uint32_t i = 0; i < n->cmd_count; ++i)
        if (n->cmds[i].kind == PORTICO_UI_DRAW_TEXT)
            OT_EXPECT_STR_EQ(n->cmds[i].text, expected);
}

static void test_password_field(bool reveal) {
    portico_ui *ui = nullptr;
    unsigned copies = 0;
    OT_REQUIRE(portico_ui_create(
                   &(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC,
                                      .clipboard = {.set_text = count_copies, .user = &copies}},
                   &ui) == OPTICS_GFX_OK);
    char buf[64] = {};
    focus_field(ui, "vp", buf, sizeof buf);
    portico_ui_textedit_opts opts = {.box = {.id = "vp"},
                                     .buf = buf,
                                     .cap = sizeof buf,
                                     .password = true,
                                     .reveal_password = reveal};
    const char *shown = reveal ? "aé界🙂" : "••••";
    portico_ui_input in = IN0;
    strcpy(in.text_utf8, "aé界🙂");
    strcpy(in.preedit_utf8, "private");
    password_frame(ui, &opts, &in, shown);
    OT_EXPECT_STR_EQ(buf, "aé界🙂");
    const float end_x = portico_ui_caret_rect(ui).x;
    OT_REQUIRE(end_x > 0.0f);

    /* A byte offset inside a UTF-8 character clamps to its beginning.
     * Pointer hits in either view must map back to the same real offset. */
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = 4});
    in = IN0;
    in.ime_delete_before = 1;
    in.ime_delete_after = 1;
    in.ime_selection = true;
    in.ime_cursor = in.ime_anchor = UINT32_MAX;
    password_frame(ui, &opts, &in, shown);
    uint32_t caret = 0;
    const portico_ui_textedit_get_caret_opts query = {.label = "vp", .out_caret = &caret};
    OT_EXPECT(portico_ui_textedit_get_caret(ui, &query) && caret == strlen("aé"));
    const optics_gfx_rect at = portico_ui_caret_rect(ui);
    OT_REQUIRE(at.x < end_x);
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = 0});
    in = IN0;
    in.cursor = (optics_gfx_point){at.x, at.y + at.h * 0.5f};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    password_frame(ui, &opts, &in, shown);
    OT_EXPECT(portico_ui_textedit_get_caret(ui, &query) && caret == strlen("aé"));

    /* Stale IME edits, copy, cut and history shortcuts expose nothing.
     * Pasting into the field remains available to password managers. */
    in = IN0;
    in.mods = PORTICO_UI_MOD_CTRL;
    in.key_count = 1;
    for (const char *key = "acxzy"; *key; ++key) {
        in.keys[0] = (portico_ui_key_event){.key = *key, .pressed = true};
        password_frame(ui, &opts, &in, shown);
        OT_EXPECT_STR_EQ(buf, "aé界🙂");
        OT_EXPECT(copies == 0);
    }
    /* Toggle twice over the same selection, with no edits in between. */
    opts.reveal_password = true;
    password_frame(ui, &opts, &IN0, "aé界🙂");
    opts.reveal_password = false;
    password_frame(ui, &opts, &IN0, "••••");
    const float hidden_end_x = portico_ui_caret_rect(ui).x;
    portico_ui_paste(ui, &(portico_ui_paste_opts){.utf8 = "WiWi", .len = 4});
    opts.multiline = true;
    password_frame(ui, &opts, &IN0, "••••");
    OT_EXPECT_STR_EQ(buf, "WiWi");
    OT_EXPECT(ui->paste_buf[0] == '\0');
    OT_EXPECT(portico_ui_caret_rect(ui).x == hidden_end_x);

    /* Reusing the widget for plain text must not revive the old value. */
    opts.password = false;
    opts.reveal_password = true;
    opts.multiline = false;
    strcpy(buf, "open");
    in.keys[0].key = 'z';
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &opts);
    portico_ui_test_end(ui);
    OT_EXPECT_STR_EQ(buf, "open");
    OT_EXPECT_STR_EQ(vp_node(ui)->semantics.value, "open");
    OT_EXPECT_STR_EQ(portico_ui_text_context_get(ui).utf8, "open");
    portico_ui_release(ui);
}

static void test_trailing_accessory_reserves_the_text_viewport(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    char buf[64] = {};
    focus_field(ui, "vp", buf, sizeof buf);
    strcpy(buf, "WWWWWWWWWWWWWWWWWWWWWWWWWWWW");
    portico_ui_textedit_set_caret(
        ui, &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = (uint32_t)strlen(buf)});
    portico_ui_textedit_opts opts = {
        .box = {.id = "vp", .width = 110.0f}, .buf = buf, .cap = sizeof buf, .password = true};
    const float insets[] = {0.0f, 30.0f, 30.0f, -8.0f, NAN};
    float full_width = 0;
    for (size_t i = 0; i < sizeof insets / sizeof insets[0]; ++i) {
        opts.trailing_inset = insets[i];
        opts.reveal_password = i == 2;
        password_frame(ui, &opts, &IN0,
                       opts.reveal_password ? buf : "••••••••••••••••••••••••••••");
        const portico_ui_node *n = vp_node(ui);
        const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
        OT_REQUIRE(clip);
        const optics_gfx_rect view = portico_ui__cmd_rel_rect(n->final_rect, clip);
        const optics_gfx_rect caret = portico_ui_caret_rect(ui);
        if (!i)
            full_width = view.w;
        OT_EXPECT(n->final_rect.w == 110.0f);
        OT_EXPECT(view.w == full_width - (insets[i] > 0.0f ? insets[i] : 0.0f));
        OT_EXPECT(fabsf(caret.x + caret.w - view.x - view.w) <= 1.0f);
    }
    portico_ui_release(ui);
}

/* A field is one widget: the well it rests on, the radius it is drawn with and
 * the adornment it carries are all its own (ADR-0196). An explicit transparent
 * BG atom means "no surface" — the app is composing chrome around the field and
 * the field must not paint a second one over it. */
static void test_explicit_transparent_bg_paints_no_surface(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[16] = "";

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){380.0f, 180.0f}; /* away from the field */
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "tf",
                                        .width = 200.0f,
                                        .height = 40.0f,
                                        .style = {.fields = PORTICO_UI_STYLE_BG,
                                                  .bg = optics_gfx_color_rgba(0, 0, 0, 0)}},
                                .buf = buf,
                                .cap = sizeof buf,
                                .placeholder = "Search",
                            });
    portico_ui_test_end(ui);

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_REQUIRE(n != nullptr);
    /* No fill rect at all: the first command is the viewport clip. */
    OT_EXPECT(n->cmd_count > 0 && n->cmds[0].kind == PORTICO_UI_DRAW_CLIP_PUSH);

    portico_ui_release(ui);
}

/* Without the atom, the field rests on the theme's sunken well: that well IS a
 * borderless control's edge (ADR-0105), and hovering washes over it instead of
 * replacing it, so the field never loses its surface to a translucent overlay
 * token. */
static void test_default_surface_is_the_well_and_hover_washes_over_it(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    portico_ui_theme theme = portico_ui_theme_dark();
    /* A wash token: hovering must composite, not substitute. */
    theme.color_hover = optics_gfx_color_rgba(0xff, 0xff, 0xff, 0x14);
    portico_ui_set_theme(ui, theme);
    char buf[16] = "";

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){10.0f, 10.0f}; /* inside the field */
    /* Two frames: interaction hit-tests last frame's arranged rect, so the
     * first frame only establishes it. */
    for (int frame = 0; frame < 2; frame++) {
        portico_ui_begin(ui, &in);
        portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                    .box = {.id = "tf", .width = 200.0f, .height = 40.0f},
                                    .buf = buf,
                                    .cap = sizeof buf,
                                });
        portico_ui_test_end(ui);
    }

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_REQUIRE(n != nullptr && n->cmd_count >= 3);
    /* [0] the well, [1] the gentle hover lift over it, [2] the text viewport clip. */
    OT_EXPECT(n->cmds[0].kind == PORTICO_UI_DRAW_RECT);
    OT_EXPECT(n->cmds[0].color == theme.color_surface_sunken);
    OT_EXPECT(n->cmds[1].kind == PORTICO_UI_DRAW_RECT);
    OT_EXPECT(n->cmds[1].color != theme.color_surface_sunken);
    OT_EXPECT(n->cmds[1].color != theme.color_hover);
    OT_EXPECT(n->cmds[2].kind == PORTICO_UI_DRAW_CLIP_PUSH);

    portico_ui_release(ui);
}

/* The leading adornment is the field's, not the app's: the glyph is drawn from
 * the widget's own box, and the text viewport starts after it, so a caret can
 * never land underneath the magnifier. */
static void test_leading_adornment_reserves_the_text_viewport(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[16] = "";

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){380.0f, 180.0f};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "tf", .width = 240.0f, .height = 40.0f},
                                .buf = buf,
                                .cap = sizeof buf,
                                .placeholder = "Search",
                                .leading_icon = PORTICO_UI_ICON_CHECK,
                                .leading_icon_size = 16.0f,
                            });
    portico_ui_test_end(ui);

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_REQUIRE(n != nullptr);
    const portico_ui_draw_cmd *glyph = vp_cmd(n, PORTICO_UI_DRAW_ICON);
    const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    const portico_ui_draw_cmd *text = vp_cmd(n, PORTICO_UI_DRAW_TEXT);
    OT_REQUIRE(glyph != nullptr && clip != nullptr && text != nullptr);
    OT_EXPECT(glyph->icon_id == PORTICO_UI_ICON_CHECK);
    OT_EXPECT(glyph->rel.w == 16.0f && glyph->rel.h == 16.0f);
    /* Squarely on the field's cross axis. */
    OT_EXPECT(glyph->rel.y == 12.0f);
    /* The text starts after the glyph plus the gap, and the clip agrees. */
    OT_EXPECT(text->rel.x >= glyph->rel.x + glyph->rel.w);
    OT_EXPECT(clip->rel.x == text->rel.x);
    /* The clip is the *viewport*, not a symmetric inset of it: with an
     * adornment the left edge moves in by glyph + gap while the right edge
     * stays at the text padding. A symmetric clip would eat glyph + gap off the
     * right — exactly the strip scroll_follow believes is visible, so the
     * caret would scroll into a region the clip removes (ADR-0196). */
    const optics_gfx_rect viewport = portico_ui__cmd_rel_rect(n->final_rect, clip);
    OT_EXPECT(viewport.w > 0.0f && viewport.h > 0.0f);
    const float right_inset = n->final_rect.x + n->final_rect.w - viewport.x - viewport.w;
    OT_EXPECT(clip->rel.x - right_inset > glyph->rel.w);
    /* Left inset = right inset + glyph + gap, i.e. the asymmetry is exactly the
     * adornment (plus one `gap`), not an arbitrary difference. */
    const float extra = clip->rel.x - right_inset - glyph->rel.w;
    OT_EXPECT(extra >= 0.0f && extra <= 24.0f);
    /* ...and the glyph itself sits inside the field. */
    OT_EXPECT(glyph->rel.x >= 0.0f && glyph->rel.x + glyph->rel.w < 240.0f);
    /* Nothing is painted over the glyph: it precedes the text clip. */
    uint32_t glyph_at = 0, clip_at = 0;
    for (uint32_t i = 0; i < n->cmd_count; i++) {
        if (&n->cmds[i] == glyph)
            glyph_at = i;
        if (&n->cmds[i] == clip)
            clip_at = i;
    }
    OT_EXPECT(glyph_at < clip_at);

    portico_ui_release(ui);
}

/* A pill field keeps its text inside the corner arc. The inset is derived from
 * the arc (r - sqrt(r^2 - (r - pad)^2)); the old "radius * 0.8" estimate pushed
 * a pill's text most of a screen to the right, where the clip erased it. */
static void test_pill_radius_keeps_text_inside_the_arc(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[16] = "";

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){380.0f, 180.0f};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "tf",
                                        .width = 240.0f,
                                        .height = 40.0f,
                                        .style = {.fields = PORTICO_UI_STYLE_CORNER_RADIUS,
                                                  .corner_radius = 999.0f}},
                                .buf = buf,
                                .cap = sizeof buf,
                                .placeholder = "Search",
                            });
    portico_ui_test_end(ui);

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "tf"));
    OT_REQUIRE(n != nullptr);
    const portico_ui_draw_cmd *text = vp_cmd(n, PORTICO_UI_DRAW_TEXT);
    const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    OT_REQUIRE(text != nullptr && clip != nullptr);
    /* A 40 px pill has a 20 px arc: the text sits at the arc's own inset, which
     * is a couple of pixels, never a fraction of the 999 the caller asked for. */
    OT_EXPECT(text->rel.x > 0.0f && text->rel.x < 20.0f);
    OT_EXPECT(clip->rel.x == text->rel.x);
    /* The clip still leaves the text a usable viewport. */
    OT_EXPECT(portico_ui__cmd_rel_rect(n->final_rect, clip).w > 0.0f);

    portico_ui_release(ui);
}

static void vp_focus_at(portico_ui *ui, char *buf, size_t cap, bool multiline, uint32_t caret) {
    vp_frame(ui, &IN0, buf, cap, multiline);
    portico_ui_set_focus(ui, portico_ui_current_id(ui, "vp"));
    portico_ui_textedit_set_caret(
        ui, &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = caret});
    vp_frame(ui, &IN0, buf, cap, multiline);
}

/* A caret at the end of an over-long line scrolls the content so the caret
 * stays inside the viewport, and the skin clips everything it scrolls to that
 * viewport — the text no longer runs past the field. */
static void test_viewport_follows_caret_to_end(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[128];
    snprintf(buf, sizeof buf, "%s", LONG_TEXT);
    vp_focus_at(ui, buf, sizeof buf, false, (uint32_t)strlen(buf));

    portico_ui_node *n = vp_node(ui);
    OT_REQUIRE(n != nullptr);
    const optics_gfx_rect box = portico_ui_node_bounds(n);
    const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    const portico_ui_draw_cmd *text = vp_cmd(n, PORTICO_UI_DRAW_TEXT);
    OT_REQUIRE(clip != nullptr && text != nullptr);
    const float inset = clip->rel.x;
    OT_EXPECT(inset > 0.0f);
    OT_EXPECT(text->rel.x < inset); /* scrolled: the run starts left of the viewport */

    const optics_gfx_rect caret = portico_ui_caret_rect(ui);
    OT_EXPECT(caret.x >= box.x + inset - 0.01f);
    OT_EXPECT(caret.x + 1.0f <= box.x + box.w - inset + 0.51f);

    /* Clamped at the content end: the caret sits on the viewport's right edge. */
    OT_EXPECT(fabsf((caret.x + 1.0f) - (box.x + box.w - inset)) <= 0.51f);

    portico_ui_release(ui);
}

/* Moving back to the start scrolls the minimum distance back to the origin,
 * and an unfocused field always rests at the origin. */
static void test_viewport_returns_to_origin(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[128];
    snprintf(buf, sizeof buf, "%s", LONG_TEXT);
    vp_focus_at(ui, buf, sizeof buf, false, (uint32_t)strlen(buf));

    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = 0});
    vp_frame(ui, &IN0, buf, sizeof buf, false);
    portico_ui_node *n = vp_node(ui);
    const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    const portico_ui_draw_cmd *text = vp_cmd(n, PORTICO_UI_DRAW_TEXT);
    OT_REQUIRE(clip != nullptr && text != nullptr);
    OT_EXPECT(fabsf(text->rel.x - clip->rel.x) < 0.01f);

    /* Scroll back to the end, then drop focus: the field rests at its origin. */
    portico_ui_textedit_set_caret(
        ui, &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = (uint32_t)strlen(buf)});
    vp_frame(ui, &IN0, buf, sizeof buf, false);
    portico_ui_set_focus(ui, 0);
    vp_frame(ui, &IN0, buf, sizeof buf, false);
    n = vp_node(ui);
    clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    text = vp_cmd(n, PORTICO_UI_DRAW_TEXT);
    OT_REQUIRE(clip != nullptr && text != nullptr);
    OT_EXPECT(fabsf(text->rel.x - clip->rel.x) < 0.01f);

    portico_ui_release(ui);
}

/* A click hit-tests against the scrolled content it was painted with: a click
 * on the viewport's right edge of a field scrolled to its end lands at the end. */
static void test_viewport_hit_test_is_scroll_aware(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[128];
    snprintf(buf, sizeof buf, "%s", LONG_TEXT);
    const uint32_t end = (uint32_t)strlen(buf);
    vp_focus_at(ui, buf, sizeof buf, false, end);

    const optics_gfx_rect box = portico_ui_node_bounds(vp_node(ui));
    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){box.x + box.w - 2.0f, box.y + box.h * 0.5f};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    vp_frame(ui, &in, buf, sizeof buf, false);
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
    vp_frame(ui, &in, buf, sizeof buf, false);

    uint32_t caret = 0;
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "vp", .out_caret = &caret}));
    OT_EXPECT(caret == end);

    portico_ui_release(ui);
}

/* Multiline: every line is laid out however many there are (the line table
 * is sized from the text, not a fixed capacity), and a caret on the last line
 * scrolls the viewport down so the caret line is fully visible. */
static void test_viewport_multiline_follows_caret_down(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[256] = "";
    for (int i = 0; i < 20; i++) {
        char line[16];
        snprintf(line, sizeof line, i ? "\nline%02d" : "line%02d", i);
        strncat(buf, line, sizeof buf - strlen(buf) - 1);
    }
    vp_focus_at(ui, buf, sizeof buf, true, (uint32_t)strlen(buf));

    portico_ui_node *n = vp_node(ui);
    OT_REQUIRE(n != nullptr);
    uint32_t lines = 0;
    for (uint32_t i = 0; i < n->cmd_count; i++)
        lines += n->cmds[i].kind == PORTICO_UI_DRAW_TEXT;
    OT_EXPECT(lines == 20u);

    const optics_gfx_rect box = portico_ui_node_bounds(n);
    const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    OT_REQUIRE(clip != nullptr);
    const optics_gfx_rect caret = portico_ui_caret_rect(ui);
    OT_EXPECT(caret.y >= box.y + clip->rel.y - 0.01f);
    OT_EXPECT(caret.y + caret.h <= box.y + box.h - clip->rel.y + 0.01f);

    portico_ui_release(ui);
}

/* The scroll is resolved against last frame's solved width. A focused field
 * whose solved width differs from that basis asks for one follow-up frame, so
 * the scroll converges even on a host that only renders on input. */
static portico_ui_response vp_flex_frame(portico_ui *ui, float display_w, char *buf, size_t cap) {
    portico_ui_input in = IN0;
    in.display_size = (optics_gfx_point){display_w, 200.0f};
    portico_ui_begin(ui, &in);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.box = {.id = "row", .flex = 1.0f}});
    portico_ui_response r = portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "vp", .flex = 1.0f}, .buf = buf, .cap = cap});
    portico_ui_row_end(ui);
    portico_ui_test_end(ui);
    return r;
}

static void test_viewport_width_change_requests_convergence(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[128];
    snprintf(buf, sizeof buf, "%s", LONG_TEXT);

    const portico_ui_id id = vp_flex_frame(ui, 400.0f, buf, sizeof buf).id;
    portico_ui_set_focus(ui, id);
    vp_flex_frame(ui, 400.0f, buf, sizeof buf);
    vp_flex_frame(ui, 400.0f, buf, sizeof buf);
    OT_EXPECT(portico_ui_focused(ui, id));
    OT_EXPECT(!ui->anim_pending); /* steady width: the basis is the solved width */

    /* The flexed field narrows: its solved width differs from the basis the
     * scroll was resolved against, so one follow-up frame is requested ... */
    vp_flex_frame(ui, 300.0f, buf, sizeof buf);
    OT_EXPECT(ui->anim_pending);
    /* ... and that frame converges. */
    vp_flex_frame(ui, 300.0f, buf, sizeof buf);
    OT_EXPECT(!ui->anim_pending);

    portico_ui_release(ui);
}

/* rest_at_end: an unfocused single-line field whose value overflows rests
 * scrolled to its end, so the tail (a path's leaf) is what shows; a value
 * that fits stays at the origin. */
static float vp_rest_text_x(portico_ui *ui, const char *text, float *inset) {
    char buf[128];
    snprintf(buf, sizeof buf, "%s", text);
    for (int i = 0; i < 2; i++) { /* frame 2 resolves against the solved width */
        portico_ui_begin(ui, &IN0);
        portico_ui_textedit(
            ui, &(portico_ui_textedit_opts){.box = {.id = "vp", .width = VW, .height = VH},
                                            .buf = buf,
                                            .cap = sizeof buf,
                                            .rest_at_end = true});
        portico_ui_test_end(ui);
    }
    const portico_ui_node *n = vp_node(ui);
    const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    const portico_ui_draw_cmd *run = vp_cmd(n, PORTICO_UI_DRAW_TEXT);
    *inset = clip ? clip->rel.x : -1.0f;
    return run ? run->rel.x : -1.0f;
}

static void test_viewport_rest_at_end(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);

    /* Reference: a focused field with the caret at the end scrolls the
     * content end (plus the caret width) onto the viewport's right edge. */
    char buf[128];
    snprintf(buf, sizeof buf, "%s", LONG_TEXT);
    vp_focus_at(ui, buf, sizeof buf, false, (uint32_t)strlen(buf));
    const float focused_x = vp_cmd(vp_node(ui), PORTICO_UI_DRAW_TEXT)->rel.x;
    portico_ui_set_focus(ui, 0);

    float inset = 0.0f;
    const float rest_x = vp_rest_text_x(ui, LONG_TEXT, &inset);
    OT_EXPECT(inset > 0.0f);
    OT_EXPECT(rest_x < inset);                            /* scrolled */
    OT_EXPECT(fabsf(rest_x - (focused_x + 1.0f)) < 0.5f); /* end on the right edge */

    const float short_x = vp_rest_text_x(ui, "abc", &inset);
    OT_EXPECT(fabsf(short_x - inset) < 0.01f);

    portico_ui_release(ui);
}

/* Losing focus drops the selection, so a select-all-on-focus field does not
 * keep painting its highlight after the user clicks elsewhere. Only the blur
 * transition clears: a selection set on a field before it is focused (a
 * rename seeding its stem) survives until that field is focused. */
static portico_ui_response blur_frame(portico_ui *ui, char *buf, size_t cap) {
    portico_ui_begin(ui, &IN0);
    portico_ui_response r = portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "blur", .width = 160.0f, .height = 32.0f},
                                        .buf = buf,
                                        .cap = cap,
                                        .select_all_on_focus = true});
    portico_ui_test_end(ui);
    return r;
}

static bool blur_selection(portico_ui *ui, uint32_t *lo, uint32_t *hi) {
    return portico_ui_textedit_get_selection(
        ui, &(portico_ui_textedit_get_selection_opts){
                .label = "blur", .out_sel_start = lo, .out_sel_end = hi});
}

static void test_select_all_on_empty_focus(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[32] = {};
    focus_field(ui, "tf", buf, sizeof buf);
    portico_ui_input in = IN0;
    for (const char *p = "12"; *p; ++p) {
        in.text_utf8[0] = *p;
        portico_ui_begin(ui, &in);
        portico_ui_textedit(ui, &(portico_ui_textedit_opts){.box = {.id = "tf"},
                                                            .buf = buf,
                                                            .cap = sizeof buf,
                                                            .select_all_on_focus = true});
        portico_ui_test_end(ui);
    }
    OT_EXPECT_STR_EQ(buf, "12");
    portico_ui_release(ui);
}

static void test_blur_clears_selection(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[64] = "/home/ming/videos";
    uint32_t lo = 0, hi = 0;

    /* Programmatic selection on a never-focused field is kept. */
    blur_frame(ui, buf, sizeof buf);
    portico_ui_textedit_set_selection(ui, &(portico_ui_textedit_set_selection_opts){
                                              .label = "blur", .sel_start = 0, .sel_end = 5});
    blur_frame(ui, buf, sizeof buf);
    OT_EXPECT(blur_selection(ui, &lo, &hi) && lo == 0 && hi == 5);

    /* Focus selects all; blur clears it. */
    portico_ui_set_focus(ui, portico_ui_current_id(ui, "blur"));
    blur_frame(ui, buf, sizeof buf);
    OT_EXPECT(blur_selection(ui, &lo, &hi) && lo == 0 && hi == (uint32_t)strlen(buf));
    portico_ui_set_focus(ui, 0);
    blur_frame(ui, buf, sizeof buf);
    OT_EXPECT(!blur_selection(ui, &lo, &hi));

    /* Refocusing selects all again. */
    portico_ui_set_focus(ui, portico_ui_current_id(ui, "blur"));
    blur_frame(ui, buf, sizeof buf);
    OT_EXPECT(blur_selection(ui, &lo, &hi) && hi - lo == (uint32_t)strlen(buf));

    portico_ui_release(ui);
}

/* ---- soft wrapping (ADR-0186 stage 2b) ---------------------------------- */

static int text_ys(const portico_ui_node *n, float *ys, int max) {
    int count = 0;
    for (uint32_t i = 0; n && i < n->cmd_count && count < max; i++)
        if (n->cmds[i].kind == PORTICO_UI_DRAW_TEXT)
            ys[count++] = n->cmds[i].rel.y;
    return count;
}

static uint32_t key_caret(portico_ui *ui, char *buf, size_t cap, int key) {
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = key, .pressed = true};
    vp_frame(ui, &in, buf, cap, true);
    uint32_t caret = UINT32_MAX;
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "vp", .out_caret = &caret}));
    return caret;
}

/* A field narrower than the text wraps it into visual lines; Up/Down, Home/End
 * and a click address those visual lines, not the hard '
' runs. */
static void test_multiline_soft_wrap(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[128];
    snprintf(buf, sizeof buf, "%s", LONG_TEXT);
    const uint32_t len = (uint32_t)strlen(buf);
    vp_focus_at(ui, buf, sizeof buf, true, 0);
    vp_frame(ui, &IN0, buf, sizeof buf, true);

    portico_ui_node *n = vp_node(ui);
    OT_REQUIRE(n != nullptr);
    float ys[16];
    const int lines = text_ys(n, ys, 16);
    OT_EXPECT(lines >= 2);    /* wrapped: one hard line became several */
    OT_EXPECT(ys[1] > ys[0]); /* distinct visual lines */

    /* Down from the first line lands on the second visual line's start. */
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = 0});
    const uint32_t down = key_caret(ui, buf, sizeof buf, PORTICO_UI_KEY_DOWN);
    OT_EXPECT(down > 0 && down < len);

    /* End from the buffer end stays there; Home goes to the LAST visual line's
     * start, which is past the second line's start. */
    portico_ui_textedit_set_caret(
        ui, &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = len});
    OT_EXPECT(key_caret(ui, buf, sizeof buf, PORTICO_UI_KEY_END) == len);
    const uint32_t home = key_caret(ui, buf, sizeof buf, PORTICO_UI_KEY_HOME);
    OT_EXPECT(home > down && home < len);

    /* Clicking the second visual line at its left edge selects its first byte,
     * exactly where Down put the caret. Reset the caret first so the field is
     * scrolled to the top and the captured line ys are current. */
    portico_ui_textedit_set_caret(ui,
                                  &(portico_ui_textedit_set_caret_opts){.label = "vp", .caret = 0});
    vp_frame(ui, &IN0, buf, sizeof buf, true);
    n = vp_node(ui);
    OT_REQUIRE(n != nullptr);
    OT_REQUIRE(text_ys(n, ys, 16) >= 2);
    const optics_gfx_rect box = portico_ui_node_bounds(n);
    const portico_ui_draw_cmd *clip = vp_cmd(n, PORTICO_UI_DRAW_CLIP_PUSH);
    OT_REQUIRE(clip != nullptr);
    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){box.x + clip->rel.x, box.y + ys[1] + (ys[1] - ys[0]) * 0.5f};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    vp_frame(ui, &in, buf, sizeof buf, true);
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
    vp_frame(ui, &in, buf, sizeof buf, true);
    uint32_t clicked = UINT32_MAX;
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "vp", .out_caret = &clicked}));
    OT_EXPECT(clicked == down);

    portico_ui_release(ui);
}

/* A trailing '\n' shows the empty last line an editor must have: two text
 * commands for "a\n", not one. */
static void test_multiline_trailing_newline_line(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.key_convention = PORTICO_UI_KEYS_PC}, &ui) ==
              OPTICS_GFX_OK);
    char buf[8] = "a\n";
    vp_frame(ui, &IN0, buf, sizeof buf, true);
    portico_ui_node *n = vp_node(ui);
    OT_REQUIRE(n != nullptr);
    float ys[4];
    OT_EXPECT(text_ys(n, ys, 4) == 2);
    portico_ui_release(ui);
}

/* ---- Key conventions (ADR-0202) ------------------------------------- */

typedef struct edit_case {
    const char *name;
    const char *init;
    uint32_t caret;
    bool multiline;
    uint32_t mods;
    int keys[2];
    const char *want;
    uint32_t want_caret;
} edit_case;

#define SUPER PORTICO_UI_MOD_SUPER
#define ALT PORTICO_UI_MOD_ALT
#define CTRL PORTICO_UI_MOD_CTRL
#define BKSP PORTICO_UI_KEY_BACKSPACE
#define DEL PORTICO_UI_KEY_DELETE

/* Run one keystroke chord against a fresh field under `conv`. */
static void run_edit_case(portico_ui_key_convention conv, const edit_case *c) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){.key_convention = conv}, &ui) == OPTICS_GFX_OK);
    char buf[64] = {};
    strncpy(buf, c->init, sizeof buf - 1);
    const portico_ui_textedit_opts opts = {
        .box = {.id = "te"}, .buf = buf, .cap = sizeof buf, .multiline = c->multiline};
    if (c->multiline)
        focus_area(ui, "te", buf, sizeof buf);
    else
        focus_field(ui, "te", buf, sizeof buf);
    portico_ui_textedit_set_caret(
        ui, &(portico_ui_textedit_set_caret_opts){.label = "te", .caret = c->caret});
    /* One settle frame so the line table reflects the buffer. */
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(ui, &opts);
    portico_ui_test_end(ui);

    portico_ui_input in = IN0;
    in.mods = c->mods;
    for (uint32_t i = 0; i < 2 && c->keys[i]; i++)
        in.keys[in.key_count++] = (portico_ui_key_event){.key = c->keys[i], .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &opts);
    portico_ui_test_end(ui);

    uint32_t cur = UINT32_MAX;
    OT_EXPECT(portico_ui_textedit_get_caret(
        ui, &(portico_ui_textedit_get_caret_opts){.label = "te", .out_caret = &cur}));
    optics_test_check();
    if (strcmp(buf, c->want) != 0 || cur != c->want_caret)
        optics_test_fail(__FILE__, __LINE__, c->name,
                         "%s: got \"%s\" caret %u, want \"%s\" caret %u", c->name, buf, cur,
                         c->want, c->want_caret);
    portico_ui_release(ui);
}

static const edit_case mac_cases[] = {
    {"Option+Left is a word",
     "hello world",
     11,
     false,
     ALT,
     {PORTICO_UI_KEY_LEFT},
     "hello world",
     6},
    {"Option+Right is a word",
     "hello world",
     0,
     false,
     ALT,
     {PORTICO_UI_KEY_RIGHT},
     "hello world",
     5},
    {"Cmd+Left is the line start",
     "hello world",
     11,
     false,
     SUPER,
     {PORTICO_UI_KEY_LEFT},
     "hello world",
     0},
    {"Cmd+Right is the line end",
     "hello world",
     0,
     false,
     SUPER,
     {PORTICO_UI_KEY_RIGHT},
     "hello world",
     11},
    {"Cmd+Left in a wrapped area",
     "ab\ncd\nef",
     4,
     true,
     SUPER,
     {PORTICO_UI_KEY_LEFT},
     "ab\ncd\nef",
     3},
    {"Cmd+Right in a wrapped area",
     "ab\ncd\nef",
     4,
     true,
     SUPER,
     {PORTICO_UI_KEY_RIGHT},
     "ab\ncd\nef",
     5},
    {"Cmd+Up is the document start",
     "ab\ncd\nef",
     4,
     true,
     SUPER,
     {PORTICO_UI_KEY_UP},
     "ab\ncd\nef",
     0},
    {"Cmd+Down is the document end",
     "ab\ncd\nef",
     4,
     true,
     SUPER,
     {PORTICO_UI_KEY_DOWN},
     "ab\ncd\nef",
     8},
    {"Up then Delete removes the whole emoji",
     "x🙂\nab",
     8,
     true,
     0,
     {PORTICO_UI_KEY_UP, DEL},
     "x\nab",
     1},
    {"Cmd+Backspace deletes to the line start", "ab\ncd", 5, true, SUPER, {BKSP}, "ab\n", 3},
    {"Cmd+Delete deletes to the line end", "ab\ncd", 3, true, SUPER, {DEL}, "ab\n", 3},
    {"Option+Delete deletes to the word end", "hello world", 0, false, ALT, {DEL}, " world", 0},
    {"Option+Backspace deletes a word", "hello world", 11, false, ALT, {BKSP}, "hello ", 6},
    {"Cmd+A selects all", "hello world", 3, false, SUPER, {'a', BKSP}, "", 0},
    {"Ctrl is not the word modifier",
     "hello world",
     11,
     false,
     CTRL,
     {PORTICO_UI_KEY_LEFT},
     "hello world",
     10},
    {"Ctrl+A is not select-all", "hello world", 11, false, CTRL, {'a', BKSP}, "hello worl", 10},
};

static const edit_case pc_cases[] = {
    {"Down then Backspace joins lines before the ideograph",
     "ab\n界",
     1,
     true,
     0,
     {PORTICO_UI_KEY_DOWN, BKSP},
     "ab界",
     2},
    {"End follows deletion in the same frame",
     "abc",
     0,
     true,
     0,
     {DEL, PORTICO_UI_KEY_END},
     "bc",
     2},
    {"Home sees the newly inserted line",
     "abc",
     1,
     true,
     0,
     {PORTICO_UI_KEY_RETURN, PORTICO_UI_KEY_HOME},
     "a\nbc",
     2},
    {"Ctrl+Left is a word",
     "hello world",
     11,
     false,
     CTRL,
     {PORTICO_UI_KEY_LEFT},
     "hello world",
     6},
    {"Ctrl+Right is the next word start",
     "hello world",
     0,
     false,
     CTRL,
     {PORTICO_UI_KEY_RIGHT},
     "hello world",
     6},
    {"Ctrl+Delete deletes to the next word", "hello world", 0, false, CTRL, {DEL}, "world", 0},
    {"Ctrl+Backspace deletes a word", "hello world", 11, false, CTRL, {BKSP}, "hello ", 6},
    {"Ctrl+Home is the document start",
     "ab\ncd\nef",
     4,
     true,
     CTRL,
     {PORTICO_UI_KEY_HOME},
     "ab\ncd\nef",
     0},
    {"Home is the line start", "ab\ncd\nef", 4, true, 0, {PORTICO_UI_KEY_HOME}, "ab\ncd\nef", 3},
    {"Ctrl+A selects all", "hello world", 3, false, CTRL, {'a', BKSP}, "", 0},
    {"Super is not the shortcut modifier",
     "hello world",
     11,
     false,
     SUPER,
     {'a', BKSP},
     "hello worl",
     10},
    {"Super+Left is a character",
     "hello world",
     11,
     false,
     SUPER,
     {PORTICO_UI_KEY_LEFT},
     "hello world",
     10},
    {"Alt+Left is a character",
     "hello world",
     11,
     false,
     ALT,
     {PORTICO_UI_KEY_LEFT},
     "hello world",
     10},
};

/* Type "hi", undo it with `undo`, redo it with `redo`; `redo_works` says
 * whether the redo chord is bound under `conv`. */
static void run_undo_case(portico_ui_key_convention conv, uint32_t undo_mods, uint32_t redo_mods,
                          int redo_key, bool redo_works) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){.key_convention = conv}, &ui) == OPTICS_GFX_OK);
    char buf[32] = {};
    const portico_ui_textedit_opts opts = {.box = {.id = "te"}, .buf = buf, .cap = sizeof buf};
    focus_field(ui, "te", buf, sizeof buf);

    portico_ui_input in = IN0;
    strncpy(in.text_utf8, "hi", sizeof in.text_utf8 - 1);
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &opts);
    portico_ui_test_end(ui);

    in = IN0;
    in.mods = undo_mods;
    in.keys[in.key_count++] = (portico_ui_key_event){.key = 'z', .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &opts);
    portico_ui_test_end(ui);
    OT_EXPECT(strcmp(buf, "") == 0);

    in = IN0;
    in.mods = redo_mods;
    in.keys[in.key_count++] = (portico_ui_key_event){.key = redo_key, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &opts);
    portico_ui_test_end(ui);
    OT_EXPECT(strcmp(buf, redo_works ? "hi" : "") == 0);
    portico_ui_release(ui);
}

static void test_key_conventions(void) {
    for (size_t i = 0; i < sizeof mac_cases / sizeof mac_cases[0]; i++)
        run_edit_case(PORTICO_UI_KEYS_MAC, &mac_cases[i]);
    for (size_t i = 0; i < sizeof pc_cases / sizeof pc_cases[0]; i++)
        run_edit_case(PORTICO_UI_KEYS_PC, &pc_cases[i]);

    run_undo_case(PORTICO_UI_KEYS_MAC, SUPER, SUPER | PORTICO_UI_MOD_SHIFT, 'z', true);
    run_undo_case(PORTICO_UI_KEYS_MAC, SUPER, SUPER, 'y', false); /* Cmd+Y is not redo */
    run_undo_case(PORTICO_UI_KEYS_PC, CTRL, CTRL | PORTICO_UI_MOD_SHIFT, 'z', true);
    run_undo_case(PORTICO_UI_KEYS_PC, CTRL, CTRL, 'y', true);

    /* NATIVE (and any unknown value) resolves to the platform's own; explicit
     * values are kept. The getter never answers NATIVE. */
#if defined(__APPLE__)
    const portico_ui_key_convention native = PORTICO_UI_KEYS_MAC;
#else
    const portico_ui_key_convention native = PORTICO_UI_KEYS_PC;
#endif
    const portico_ui_key_convention asked[] = {PORTICO_UI_KEYS_NATIVE, PORTICO_UI_KEYS_PC,
                                               PORTICO_UI_KEYS_MAC, (portico_ui_key_convention)7};
    const portico_ui_key_convention want[] = {native, PORTICO_UI_KEYS_PC, PORTICO_UI_KEYS_MAC,
                                              native};
    for (size_t i = 0; i < 4; i++) {
        portico_ui *ui = nullptr;
        OT_REQUIRE(portico_ui_create(&(portico_ui_desc){.key_convention = asked[i]}, &ui) ==
                   OPTICS_GFX_OK);
        OT_EXPECT(portico_ui_get_key_convention(ui) == want[i]);
        portico_ui_release(ui);
    }
    OT_EXPECT(portico_ui_get_key_convention(nullptr) == native);
}

#undef SUPER
#undef ALT
#undef CTRL
#undef BKSP
#undef DEL

int main(void) {
    test_password_field(false);
    test_password_field(true);
    test_trailing_accessory_reserves_the_text_viewport();
    test_explicit_transparent_bg_paints_no_surface();
    test_default_surface_is_the_well_and_hover_washes_over_it();
    test_leading_adornment_reserves_the_text_viewport();
    test_pill_radius_keeps_text_inside_the_arc();
    test_multiline_soft_wrap();
    test_multiline_trailing_newline_line();
    test_insert_ascii();
    test_backspace_and_delete();
    test_cursor_navigation();
    test_multiline_enter_inserts_newline();
    test_multiline_selection_and_copy();
    test_textedit_cursor_hint();
    test_textedit_vertical_centering();
    test_textedit_caret_coverage();
    test_textedit_ime_preedit_and_commit();
    test_composed_geometry(false, 240, "sdf", false);
    test_composed_geometry(true, 240, "sdf", false);
    test_composed_geometry(false, 64, "abcdefghi", false);
    test_composed_geometry(true, 80, "abc中文def中文ghi中文jkl中文", true);
    test_composed_geometry(true, 240, "ab\ncd", true);
    test_composition_bidi_intervals();
    test_composition_selection();
    test_scoped_ime();
    test_double_click_selects_word();
    test_ctrl_arrow_word_navigation();
    test_textedit_undo_redo();
    test_key_conventions();
    test_viewport_follows_caret_to_end();
    test_viewport_returns_to_origin();
    test_viewport_hit_test_is_scroll_aware();
    test_viewport_multiline_follows_caret_down();
    test_viewport_width_change_requests_convergence();
    test_viewport_rest_at_end();
    test_select_all_on_empty_focus();
    test_blur_clears_selection();
    return OT_REPORT();
}
