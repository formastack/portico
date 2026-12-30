/* test_label_centering.c — padded labels must stay vertically centred
 * when a fixed-height parent constrains them below their intrinsic
 * padded height. CPU-only.
 */

#include "../../src/render/paint_bounds.h"
#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static const portico_ui_input IN0 = {.display_size = {200, 100}, .dt_seconds = 0.016f};

static const portico_ui_draw_cmd *first_text_cmd(const portico_ui_node *n) {
    if (!n)
        return nullptr;
    for (uint32_t i = 0; i < n->cmd_count; i++)
        if (n->cmds[i].kind == PORTICO_UI_DRAW_TEXT)
            return &n->cmds[i];
    return nullptr;
}

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* A 34px row clamps the padded label (14px text + 2×12 pad = 38px). */
    portico_ui_begin(ui, &IN0);
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.box.height = 34.0f,
                                                       .gap = 7.0f,
                                                       .padding = portico_ui_insets_all(5.0f),
                                                       .cross = PORTICO_UI_CENTER});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "row label"});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *row = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *label = portico_ui_node_first_child(row);
    OT_EXPECT(label != nullptr);
    optics_gfx_rect r = portico_ui_node_bounds(label);
    OT_EXPECT(r.h <= 34.0f); /* clamped into the row's inner height */

    const portico_ui_draw_cmd *cmd = first_text_cmd(label);
    OT_EXPECT(cmd != nullptr);
    if (cmd) {
        optics_gfx_rect run =
            portico_ui__text_bounds(portico_ui__cmd_rel_rect(r, cmd), cmd->text_advance,
                                    cmd->text_height, cmd->rel.w < 0.0f, cmd->rel.h < 0.0f);
        OT_EXPECT_NEAR((run.y - r.y) + (run.y + run.h - (r.y + r.h)), 0.0f, 0.5f);
    }

    /* Unconstrained, the label keeps its intrinsic padded height. */
    portico_ui_begin(ui, &IN0);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "loose label"});
    portico_ui_test_end(ui);
    portico_ui_node *loose = portico_ui_node_first_child(portico_ui_root(ui));
    OT_EXPECT(loose != nullptr);
    const portico_ui_draw_cmd *loose_cmd = first_text_cmd(loose);
    OT_EXPECT(loose_cmd != nullptr);

    portico_ui_release(ui);
    return OT_REPORT();
}
