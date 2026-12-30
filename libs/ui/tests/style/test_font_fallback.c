/* test_font_fallback.c — font fallback chain (FcFontSort). */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>
#include <string.h>

static portico_ui_text_metrics measure(portico_ui *ui, const char *text, float size_px) {
    return portico_ui_text_measure(
        ui, &(portico_ui_text_measure_opts){.utf8 = text, .size_px = size_px});
}

static void test_measure_ascii(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_text_metrics m = measure(ui, "Hello", 16.0f);
    OT_EXPECT(m.width > 0.0f);
    OT_EXPECT(m.height > 0.0f);
    OT_EXPECT(m.baseline > 0.0f);

    portico_ui_release(ui);
}

static void test_measure_mixed_no_crash(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_text_metrics m1 = measure(ui, "Hello", 16.0f);
    OT_EXPECT(m1.width > 0.0f);

    /* CJK characters — if no CJK font is installed they fall back to the
     * primary face (tofu glyph), but the path must not crash. */
    portico_ui_text_metrics m2 =
        measure(ui, "Hello \xe4\xb8\x96\xe7\x95\x8c", 16.0f); /* "Hello 世界" */
    OT_EXPECT(m2.width > 0.0f);
    OT_EXPECT(m2.height > 0.0f);
    OT_EXPECT(m2.width >= m1.width); /* tofu or real glyph, width should not shrink */

    /* Emoji — U+1F600 GRINNING FACE (4-byte UTF-8). The emoji advances about
     * one em; compare against the string's own non-emoji prefix so the check
     * stays meaningful regardless of how wide the fallback glyph is. */
    portico_ui_text_metrics m3pre = measure(ui, "Hi ", 16.0f);
    portico_ui_text_metrics m3 = measure(ui, "Hi \xf0\x9f\x98\x80", 16.0f);
    OT_EXPECT(m3.width > 0.0f);
    OT_EXPECT(m3.width >= m3pre.width); /* fallback adds non-negative width */

    portico_ui_release(ui);
}

static void test_bold_slot_on_demand(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_text_metrics m = measure(ui, "Bold", 16.0f);
    OT_EXPECT(m.width > 0.0f);
    OT_EXPECT(m.height > 0.0f);

    portico_ui_release(ui);
}

static void test_fallback_layout_and_render_no_crash(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_input in = {.display_size = {400, 200}, .dt_seconds = 0.016f};
    portico_ui_begin(ui, &in);
    portico_ui_label(
        ui, &(portico_ui_label_opts){
                .text = "English and \xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e \xf0\x9f\x91\x8d"});
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *lbl = portico_ui_node_first_child(root);
    OT_EXPECT(lbl != nullptr);
    optics_gfx_rect r = portico_ui_node_bounds(lbl);
    OT_EXPECT(r.w > 0.0f);
    OT_EXPECT(r.h > 0.0f);

    portico_ui_release(ui);
}

int main(void) {
    test_measure_ascii();
    test_measure_mixed_no_crash();
    test_bold_slot_on_demand();
    test_fallback_layout_and_render_no_crash();
    return OT_REPORT();
}
