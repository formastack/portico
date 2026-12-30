/* test_radio.c — radio appearance checkbox mutual exclusion. */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static const portico_ui_input IN0 = {.display_size = {400, 200}, .dt_seconds = 0.016f};

static void test_radio_focus_selects(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool opt_a = false;
    bool opt_b = false;

    /* frame 1: build two radios */
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){.label = "A",
                                                        .value = &opt_a,
                                                        .appearance = PORTICO_UI_CHECKBOX_RADIO});
    portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){.label = "B",
                                                        .value = &opt_b,
                                                        .appearance = PORTICO_UI_CHECKBOX_RADIO});
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    /* frame 2: focus radio B and press Return */
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_RETURN, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_column_begin(ui, nullptr);
    portico_ui_id id_b = portico_ui_current_id(ui, "B");
    portico_ui_set_focus(ui, id_b);
    portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){.label = "A",
                                                        .value = &opt_a,
                                                        .appearance = PORTICO_UI_CHECKBOX_RADIO});
    bool changed_b = portico_ui_checkbox(
                         ui, &(portico_ui_checkbox_opts){.label = "B",
                                                         .value = &opt_b,
                                                         .appearance = PORTICO_UI_CHECKBOX_RADIO})
                         .changed;
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    OT_EXPECT(changed_b == true);
    OT_EXPECT(opt_b == true);

    portico_ui_release(ui);
}

static void test_radio_no_change_when_disabled(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool opt_a = false;

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){50, 15};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    bool changed =
        portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){.label = "A",
                                                            .value = &opt_a,
                                                            .appearance = PORTICO_UI_CHECKBOX_RADIO,
                                                            .box = {.disabled = true}})
            .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed == false);
    OT_EXPECT(opt_a == false);

    portico_ui_release(ui);
}

int main(void) {
    test_radio_focus_selects();
    test_radio_no_change_when_disabled();
    return OT_REPORT();
}
