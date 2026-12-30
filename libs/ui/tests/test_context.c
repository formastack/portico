#include "../src/internal.h"
#include "optics_test.h"
#include "ui_test.h"

static void test_initial_theme(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);
    const portico_ui_theme defaults = portico_ui_theme_default();
    OT_EXPECT(portico_ui_get_theme(ui).color_bg == defaults.color_bg);
    OT_EXPECT(portico_ui_scale(ui) == 1.0f);
    portico_ui_release(ui);

    portico_ui_theme palette = {};
    const portico_ui_desc desc = {.theme = &palette, .scale = 2.0f};
    OT_REQUIRE(portico_ui_create(&desc, &ui) == OPTICS_GFX_OK);
    palette = portico_ui_theme_dark();
    const portico_ui_theme initial = portico_ui_get_theme(ui);
    OT_EXPECT(portico_ui_scale(ui) == 2.0f);
    OT_EXPECT(initial.color_bg == 0);
    OT_EXPECT(initial.color_fg == 0);
    OT_EXPECT(initial.color_slider_knob == 0);
    OT_EXPECT(initial.font_weight == 400.0f);
    OT_EXPECT(initial.slider_knob_size == 14.0f);

    palette.color_bg = 0;
    palette.font_size_title = 0;
    portico_ui_set_theme(ui, palette);
    const portico_ui_theme updated = portico_ui_get_theme(ui);
    OT_EXPECT(updated.color_bg == 0);
    OT_EXPECT(updated.color_fg == palette.color_fg);
    OT_EXPECT_NEAR(updated.font_size_title, palette.font_size * (24.0f / 14.0f), 0.001f);
    portico_ui_release(ui);
}

static void test_input_snapshot(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_get_theme(ui).color_bg == portico_ui_theme_default().color_bg);

    portico_ui_input in = {
        .cursor = {12, 7},
        .key_count = UINT32_MAX,
        .display_size = {100, 100},
        .dt_seconds = 0.016f,
        .preedit_utf8 = "abc",
        .pen_active = true,
        .pen_pressure = 0.5f,
        .key_state.overflowed = true,
    };
    in.key_state.down['a' / 32] = UINT32_C(1) << ('a' % 32);
    portico_ui_begin(ui, &in);
    in = (portico_ui_input){};
    OT_EXPECT(ui->input.cursor.x == 12);
    OT_EXPECT(ui->input.key_count == PORTICO_UI_INPUT_MAX_KEYS);
    OT_EXPECT(portico_ui_dt(ui) == 0.016f);
    OT_EXPECT_STR_EQ(ui->input.preedit_utf8, "abc");
    OT_EXPECT(ui->input.pen_active && ui->input.pen_pressure == 0.5f);
    OT_EXPECT(ui->input.key_state.overflowed);
    OT_EXPECT(portico_ui_input_key_down(&ui->input, 'a'));
    OT_EXPECT(!portico_ui_input_key_down(&ui->input, PORTICO_UI_KEY_F12 + 1));
    portico_ui_test_end(ui);

    memset(in.text_utf8, 'a', sizeof in.text_utf8);
    memset(in.preedit_utf8, 'b', sizeof in.preedit_utf8);
    memcpy(in.preedit_utf8 + sizeof in.preedit_utf8 - 3, "拼", 3);
    portico_ui_begin(ui, &in);
    OT_EXPECT(ui->input.text_utf8[sizeof in.text_utf8 - 1] == '\0');
    OT_EXPECT(ui->input.preedit_utf8[sizeof in.preedit_utf8 - 3] == '\0');
    OT_EXPECT(in.text_utf8[sizeof in.text_utf8 - 1] == 'a');
    portico_ui_test_end(ui);

    portico_ui_begin(ui, nullptr);
    OT_EXPECT(ui->input.key_count == 0);
    OT_EXPECT(!portico_ui_input_key_down(&ui->input, 'a'));
    OT_EXPECT(!ui->input.pen_active && !ui->input.preedit_utf8[0]);
    portico_ui_test_end(ui);
    portico_ui_release(ui);
}

int main(void) {
    test_initial_theme();
    test_input_snapshot();
    return OT_REPORT();
}
