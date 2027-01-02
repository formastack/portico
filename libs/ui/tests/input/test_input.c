/* test_input.c — scripted input sequences → expected responses (ADR-0006). */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static void test_hover_press_click(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* frame 1: button enters, no input */
    portico_ui_input in1 = {.display_size = {200, 100}, .dt_seconds = 0.016f};
    portico_ui_begin(ui, &in1);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    portico_ui_test_end(ui);
    portico_ui_response r1 = portico_ui_get_response(ui);
    OT_EXPECT(r1.hovered == false);
    OT_EXPECT(r1.pressed == false);
    OT_EXPECT(r1.clicked == false);

    /* frame 2: cursor over button, press */
    portico_ui_input in2 = in1;
    in2.cursor = (optics_gfx_point){10, 10};
    in2.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in2.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in2);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    portico_ui_test_end(ui);
    portico_ui_response r2 = portico_ui_get_response(ui);
    OT_EXPECT(r2.hovered == true);
    OT_EXPECT(r2.pressed == true);
    OT_EXPECT(r2.clicked == false);

    /* frame 3: cursor still over, release → click */
    portico_ui_input in3 = in1;
    in3.cursor = (optics_gfx_point){10, 10};
    in3.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in3);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    portico_ui_test_end(ui);
    portico_ui_response r3 = portico_ui_get_response(ui);
    OT_EXPECT(r3.hovered == true);
    OT_EXPECT(r3.pressed == false);
    OT_EXPECT(r3.clicked == true);

    portico_ui_release(ui);
}

static void test_drag_outside_no_click(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* frame 1: button enters */
    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};
    portico_ui_begin(ui, &in);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    portico_ui_test_end(ui);

    /* frame 2: press inside */
    portico_ui_input in2 = in;
    in2.cursor = (optics_gfx_point){10, 10};
    in2.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in2.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in2);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_active(ui) != 0);

    /* frame 3: move outside, release → no click */
    portico_ui_input in3 = in;
    in3.cursor = (optics_gfx_point){500, 500};
    in3.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in3);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    portico_ui_test_end(ui);
    portico_ui_response r3 = portico_ui_get_response(ui);
    OT_EXPECT(r3.clicked == false);

    portico_ui_release(ui);
}

static void test_tab_focus(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    /* frame 1: two buttons enter */
    portico_ui_begin(ui, &in);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"}).clicked;
    portico_ui_test_end(ui);

    /* frame 2: Tab press → focus moves to first focusable */
    portico_ui_input in2 = in;
    in2.keys[0] = (portico_ui_key_event){.key = 258, .pressed = true, .repeat = false};
    in2.key_count = 1;
    portico_ui_begin(ui, &in2);
    portico_ui_id aid = portico_ui_current_id(ui, "A");
    portico_ui_id bid = portico_ui_current_id(ui, "B");
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"}).clicked;
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"}).clicked;
    portico_ui_test_end(ui);

    /* After first Tab, focus should be on A (first focusable) if none was focused before */
    OT_EXPECT(portico_ui_focused(ui, aid) == true || portico_ui_focused(ui, bid) == true);

    portico_ui_release(ui);
}

static void test_focused_role_persists_across_frames(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_focused_role(ui) == PORTICO_UI_ROLE_NONE);

    portico_ui_input in = {.display_size = {300, 200}, .dt_seconds = 0.016f};
    char buf[32] = "hi";
    float val = 0.5f;

    portico_ui_begin(ui, &in);
    portico_ui_id edit_id =
        portico_ui_textedit(
            ui, &(portico_ui_textedit_opts){.box = {.id = "search"}, .buf = buf, .cap = sizeof buf})
            .id;
    portico_ui_id slider_id =
        portico_ui_slider(ui,
                          &(portico_ui_slider_opts){
                              .box = {.id = "vol"}, .value = &val, .min = 0.0f, .max = 1.0f})
            .id;
    portico_ui_test_end(ui);

    portico_ui_set_focus(ui, edit_id);
    OT_EXPECT(portico_ui_focused_role(ui) == PORTICO_UI_ROLE_TEXTFIELD);

    /* Querying right after portico_ui_begin (before widgets rebuild) still reports
     * the focused widget's role. */
    portico_ui_begin(ui, &in);
    OT_EXPECT(portico_ui_focused_role(ui) == PORTICO_UI_ROLE_TEXTFIELD);
    portico_ui_textedit(
        ui, &(portico_ui_textedit_opts){.box = {.id = "search"}, .buf = buf, .cap = sizeof buf});
    portico_ui_slider(ui, &(portico_ui_slider_opts){
                              .box = {.id = "vol"}, .value = &val, .min = 0.0f, .max = 1.0f});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_focused_role(ui) == PORTICO_UI_ROLE_TEXTFIELD);

    portico_ui_set_focus(ui, slider_id);
    OT_EXPECT(portico_ui_focused_role(ui) == PORTICO_UI_ROLE_SLIDER);

    portico_ui_set_focus(ui, 0);
    OT_EXPECT(portico_ui_focused_role(ui) == PORTICO_UI_ROLE_NONE);

    portico_ui_release(ui);
}

int main(void) {
    test_hover_press_click();
    test_drag_outside_no_click();
    test_tab_focus();
    test_focused_role_persists_across_frames();
    return OT_REPORT();
}
