/* test_static_damage.c — a settled paragraph-heavy scene reports no damage,
 * and an edit reports damage inside the display (ADR-0143/0186). */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>
#include <portico/ui/patterns.h>
#include <string.h>

static const portico_ui_input IN0 = {.display_size = {480, 320}, .dt_seconds = 0.016f};

static char g_note[256] = "A note long enough that a narrow field wraps it across several visual "
                          "lines, so every frame runs the paragraph cache and the line builder.";

static void frame(portico_ui *ui) {
    portico_ui_begin(ui, &IN0);
    (void)portico_ui_label(ui, &(portico_ui_label_opts){
                                   .box = {.id = "just", .max_width = 200},
                                   .text = "alpha beta gamma delta epsilon zeta eta theta",
                                   .wrap = true,
                                   .justify = true,
                               });
    (void)portico_ui_progress(ui, &(portico_ui_progress_opts){
                                      .box = {.id = "bar", .width = 160.0f},
                                      .value = 0.4f,
                                  });
    (void)portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                      .box = {.id = "note", .width = 220, .height = 96},
                                      .buf = g_note,
                                      .cap = sizeof g_note,
                                      .multiline = true,
                                  });
    portico_ui_test_end(ui);
}

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(ui != nullptr);

    /* Settle: identical builds must stop reporting damage. */
    frame(ui);
    frame(ui);
    frame(ui);
    OT_EXPECT(!portico_ui_frame_needs_repaint(ui));
    optics_gfx_rect rects[PORTICO_UI_DAMAGE_RECTS_CAPACITY];
    OT_EXPECT(portico_ui_damage_rects(
                  ui, &(portico_ui_damage_opts){
                          .rects = rects, .capacity = PORTICO_UI_DAMAGE_RECTS_CAPACITY}) == 0);

    /* One character changes: the scene repaints, inside the display. */
    g_note[0] = g_note[0] == 'A' ? 'B' : 'A';
    frame(ui);
    OT_EXPECT(portico_ui_frame_needs_repaint(ui));
    const uint32_t count = portico_ui_damage_rects(
        ui,
        &(portico_ui_damage_opts){.rects = rects, .capacity = PORTICO_UI_DAMAGE_RECTS_CAPACITY});
    OT_EXPECT(count > 0);
    for (uint32_t i = 0; i < count; i++) {
        OT_EXPECT(rects[i].w > 0.0f && rects[i].h > 0.0f);
        OT_EXPECT(rects[i].x >= -0.5f && rects[i].y >= -0.5f);
        OT_EXPECT(rects[i].x + rects[i].w <= 480.5f);
        OT_EXPECT(rects[i].y + rects[i].h <= 320.5f);
    }

    /* Settle again after the edit. */
    frame(ui);
    frame(ui);
    OT_EXPECT(!portico_ui_frame_needs_repaint(ui));

    portico_ui_release(ui);
    return OT_REPORT();
}
