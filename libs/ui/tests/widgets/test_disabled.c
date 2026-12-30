/* test_disabled.c — disabled widget state (portico_ui_box.disabled).
 *
 * Verifies that disabled widgets do not respond to clicks, do not
 * receive focus, and report PORTICO_UI_A11Y_DISABLED in semantics. */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>
#include <string.h>

static const portico_ui_input IN0 = {.display_size = {400, 200}, .dt_seconds = 0.016f};

static void test_disabled_button_no_click(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* frame 1: build disabled button at (0,0) 100x30 */
    portico_ui_begin(ui, &IN0);
    portico_ui_button(ui,
                      &(portico_ui_button_opts){.label = "Click me", .box = {.disabled = true}});
    portico_ui_test_end(ui);

    /* frame 2: click inside the button */
    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){50, 15};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    bool clicked = portico_ui_button(ui, &(portico_ui_button_opts){.label = "Click me",
                                                                   .box = {.disabled = true}})
                       .clicked;
    portico_ui_test_end(ui);

    OT_EXPECT(clicked == false);

    portico_ui_release(ui);
}

static void test_disabled_slider_no_change(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    float val = 0.5f;

    /* frame 1 */
    portico_ui_begin(ui, &IN0);
    portico_ui_slider(
        ui, &(portico_ui_slider_opts){
                .label = "s", .value = &val, .min = 0.0f, .max = 1.0f, .box = {.disabled = true}});
    portico_ui_test_end(ui);

    /* frame 2: drag inside slider */
    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){80, 15};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    bool changed = portico_ui_slider(ui, &(portico_ui_slider_opts){.label = "s",
                                                                   .value = &val,
                                                                   .min = 0.0f,
                                                                   .max = 1.0f,
                                                                   .box = {.disabled = true}})
                       .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed == false);
    OT_EXPECT_NEAR(val, 0.5f, 0.001f);

    portico_ui_release(ui);
}

static void test_disabled_checkbox_no_toggle(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool on = false;

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){50, 15};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_checkbox(
        ui, &(portico_ui_checkbox_opts){.label = "cb", .value = &on, .box = {.disabled = true}});
    portico_ui_test_end(ui);

    OT_EXPECT(on == false);

    portico_ui_release(ui);
}

static void test_disabled_textfield_no_input(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    char buf[64] = "hello";

    /* frame 1: build disabled textfield */
    portico_ui_begin(ui, &IN0);
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .disabled = true},
                                                        .buf = buf,
                                                        .cap = sizeof buf});
    portico_ui_test_end(ui);

    /* frame 2: send keys — should be ignored */
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = 'X', .pressed = true};
    in.text_utf8[0] = 'X';
    in.text_utf8[1] = '\0';
    portico_ui_begin(ui, &in);
    bool changed =
        portico_ui_textedit(ui, &(portico_ui_textedit_opts){.box = {.id = "tf", .disabled = true},
                                                            .buf = buf,
                                                            .cap = sizeof buf})
            .changed;
    portico_ui_test_end(ui);

    OT_EXPECT(changed == false);
    OT_EXPECT(strcmp(buf, "hello") == 0);

    portico_ui_release(ui);
}

static void a11y_cb(const portico_ui_semantics *s, optics_gfx_rect bounds, portico_ui_id id,
                    portico_ui_id parent, void *user) {
    (void)bounds;
    (void)id;
    (void)parent;
    if (s->flags & PORTICO_UI_A11Y_DISABLED)
        *(bool *)user = true;
}

static void test_disabled_a11y_flag(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &IN0);
    portico_ui_button(ui,
                      &(portico_ui_button_opts){.label = "disabled", .box = {.disabled = true}});
    portico_ui_test_end(ui);

    bool found = false;
    portico_ui_accessibility_walk(ui, a11y_cb, &found);

    OT_EXPECT(found == true);

    portico_ui_release(ui);
}

int main(void) {
    test_disabled_button_no_click();
    test_disabled_slider_no_change();
    test_disabled_checkbox_no_toggle();
    test_disabled_textfield_no_input();
    test_disabled_a11y_flag();
    return OT_REPORT();
}
