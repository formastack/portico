/* test_opacity.c — portico_ui_set_opacity: the frame-scoped, node-stamped fade.
 *
 * The switch stamps each node's isolated visual group without modifying
 * its source paint colours, so
 * siblings built at different opacities coexist in one frame, and reset
 * to 1.0 at portico_ui_begin so a forgotten restore cannot dim the next frame.
 * CPU-only; reads the node's draw list via render/drawlist.h (same pattern as
 * test_drawlist_hash).
 */

#include "../../src/internal.h"
#include "../../src/render/drawlist.h"
#include "../../src/store/node.h"
#include "../../src/style/style.h"
#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static const portico_ui_input IN0 = {.display_size = {200, 100}, .dt_seconds = 0.016f};

static uint8_t alpha_of(optics_gfx_color c) {
    return (uint8_t)(c >> 24);
}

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

    /* Default, and the setter clamps into 0..1. */
    OT_EXPECT(portico_ui_opacity(ui) == 1.0f);
    portico_ui_set_opacity(ui, 1.7f);
    OT_EXPECT(portico_ui_opacity(ui) == 1.0f);
    portico_ui_set_opacity(ui, -0.25f);
    OT_EXPECT(portico_ui_opacity(ui) == 0.0f);
    portico_ui_set_opacity(ui, 1.0f);

    const float full = (float)alpha_of(portico_ui_get_theme(ui).color_fg);

    /* Frame 1: two labels at different opacities — per-node stamps. */
    portico_ui_begin(ui, &IN0);
    portico_ui_set_opacity(ui, 0.5f);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "dimmed"});
    portico_ui_set_opacity(ui, 1.0f);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "solid"});
    portico_ui_test_end(ui);

    portico_ui_node *dimmed = portico_ui_node_first_child(portico_ui_root(ui));
    portico_ui_node *solid = dimmed ? dimmed->next_sibling : nullptr;
    const portico_ui_draw_cmd *dim_cmd = first_text_cmd(dimmed);
    const portico_ui_draw_cmd *solid_cmd = first_text_cmd(solid);
    OT_EXPECT(dim_cmd != nullptr);
    OT_EXPECT(solid_cmd != nullptr);
    OT_EXPECT(alpha_of(dim_cmd->color) == (uint8_t)full);
    OT_EXPECT(dimmed->opacity == 0.5f);
    OT_EXPECT(alpha_of(solid_cmd->color) == (uint8_t)full);

    /* Frame 2: the switch reset with portico_ui_begin — no restore needed. */
    portico_ui_begin(ui, &IN0);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "dimmed"});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "solid"});
    portico_ui_test_end(ui);
    dimmed = portico_ui_node_first_child(portico_ui_root(ui));
    dim_cmd = first_text_cmd(dimmed);
    OT_EXPECT(dim_cmd != nullptr);
    OT_EXPECT(alpha_of(dim_cmd->color) == (uint8_t)full);

    /* Straight sRGB contract: portico_ui__opacity_color scales only alpha while
     * preserving straight RGB verbatim (canonicalizing a == 0 to 0). */
    optics_gfx_color white = optics_gfx_color_rgba(255, 200, 100, 255);
    optics_gfx_color half_white = portico_ui__opacity_color(white, 0.5f);
    OT_EXPECT(half_white == optics_gfx_color_rgba(255, 200, 100, 128));
    OT_EXPECT(portico_ui__opacity_color(white, 0.0f) == 0u);
    OT_EXPECT(portico_ui__opacity_color(white, 1.0f) == white);

    portico_ui_release(ui);
    return OT_REPORT();
}
