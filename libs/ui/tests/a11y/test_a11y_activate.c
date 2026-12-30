/* test_a11y_activate.c — AT activation seam (ADR-0062).
 *
 * portico_ui_a11y_activate records a pending id; the next frame's portico_ui__interact
 * reports clicked for that node (focusable + not disabled), moves focus,
 * and the request is single-shot. Pointer occlusion does not block it;
 * disabled does.
 */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static const portico_ui_input IN0 = {.display_size = {400, 200}, .dt_seconds = 0.016f};

/* Helper: one frame with a single button; returns the button's id and
 * whether it reported clicked. */
static portico_ui_id build_button_frame(portico_ui *ui, bool *clicked) {
    portico_ui_begin(ui, &IN0);
    *clicked = portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"}).clicked;
    portico_ui_id id = portico_ui_get_response(ui).id;
    portico_ui_test_end(ui);
    return id;
}

/* Activation fires on the next frame, moves focus, and is single-shot. */
static void test_activate_fires_and_focuses(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool clicked = false;
    portico_ui_id id = build_button_frame(ui, &clicked);
    OT_EXPECT(id != 0);
    OT_EXPECT(!clicked);
    OT_EXPECT(!portico_ui_focused(ui, id));

    /* The request lands between frames (the AT-SPI pump runs after
     * portico_ui_end); the upcoming build must report the click. */
    portico_ui_a11y_activate(ui, id);
    clicked = false;
    build_button_frame(ui, &clicked);
    OT_EXPECT(clicked);
    OT_EXPECT(portico_ui_focused(ui, id));

    /* Single-shot: the following frames see no further clicks. */
    clicked = false;
    build_button_frame(ui, &clicked);
    OT_EXPECT(!clicked);
    clicked = false;
    build_button_frame(ui, &clicked);
    OT_EXPECT(!clicked);

    portico_ui_release(ui);
}

/* A request for a nonexistent id is dropped at frame end and never fires. */
static void test_activate_unknown_id_dropped(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool clicked = false;
    portico_ui_id id = build_button_frame(ui, &clicked);
    (void)id;

    portico_ui_a11y_activate(ui, 0xDEADBEEF);
    clicked = false;
    build_button_frame(ui, &clicked);
    OT_EXPECT(!clicked);
    /* …and does not linger into a later frame either. */
    clicked = false;
    build_button_frame(ui, &clicked);
    OT_EXPECT(!clicked);

    portico_ui_release(ui);
}

/* A newer request replaces an unconsumed older one (single pending slot). */
static void test_activate_replaces_pending(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool clicked = false;
    portico_ui_id id = build_button_frame(ui, &clicked);

    portico_ui_a11y_activate(ui, 0xDEADBEEF); /* stale, then replaced */
    portico_ui_a11y_activate(ui, id);
    clicked = false;
    build_button_frame(ui, &clicked);
    OT_EXPECT(clicked);

    portico_ui_release(ui);
}

/* Disabled widgets do not activate, and the request is consumed/dropped so
 * it cannot fire later if the widget becomes enabled again mid-frame. */
static void test_activate_disabled_blocked(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool disabled = true;
    portico_ui_id id = 0;
    bool clicked = false;

    /* frame 1: disabled button */
    portico_ui_begin(ui, &IN0);
    clicked = portico_ui_button(
                  ui, &(portico_ui_button_opts){.box = {.disabled = disabled}, .label = "No"})
                  .clicked;
    id = portico_ui_get_response(ui).id;
    portico_ui_test_end(ui);
    OT_EXPECT(id != 0);
    OT_EXPECT(!clicked);

    /* activation request → blocked by disabled; no focus move */
    portico_ui_a11y_activate(ui, id);
    portico_ui_begin(ui, &IN0);
    clicked = portico_ui_button(
                  ui, &(portico_ui_button_opts){.box = {.disabled = disabled}, .label = "No"})
                  .clicked;
    portico_ui_test_end(ui);
    OT_EXPECT(!clicked);
    OT_EXPECT(!portico_ui_focused(ui, id));

    /* enabled again: the dropped request must NOT fire retroactively */
    disabled = false;
    portico_ui_begin(ui, &IN0);
    clicked = portico_ui_button(
                  ui, &(portico_ui_button_opts){.box = {.disabled = disabled}, .label = "No"})
                  .clicked;
    portico_ui_test_end(ui);
    OT_EXPECT(!clicked);

    /* fresh request now fires */
    portico_ui_a11y_activate(ui, id);
    portico_ui_begin(ui, &IN0);
    clicked = portico_ui_button(
                  ui, &(portico_ui_button_opts){.box = {.disabled = disabled}, .label = "No"})
                  .clicked;
    portico_ui_test_end(ui);
    OT_EXPECT(clicked);
    OT_EXPECT(portico_ui_focused(ui, id));

    portico_ui_release(ui);
}

/* Occlusion does not block AT activation: a transient popup over the
 * button swallows its pointer interaction but not the a11y request. */
static void test_activate_bypasses_occlusion(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* frame 1: button under an open full-window popup (POPUP band
     * occludes; a BACKDROP would be hit-transparent) */
    bool clicked = false;
    portico_ui_begin(ui, &IN0);
    clicked = portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"}).clicked;
    portico_ui_id id = portico_ui_get_response(ui).id;
    portico_ui_place_open(ui, "cover");
    if (portico_ui_place_begin(ui, &(portico_ui_place_opts){.band = PORTICO_UI_BAND_POPUP,
                                                            .mode = PORTICO_UI_PLACE_EXACT,
                                                            .rect = {0, 0, 400, 200},
                                                            .transient = true,
                                                            .layout = {.box = {.id = "cover"}}})) {
        portico_ui_size(ui, 400, 200);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "cover"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(!clicked);

    /* frame 2: pointer press over the covered button — occluded, and the
     * press is inside the popup so it does not even dismiss it */
    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){20, 20};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    clicked = portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"}).clicked;
    bool pressed = portico_ui_get_response(ui).pressed;
    if (portico_ui_place_begin(ui, &(portico_ui_place_opts){.band = PORTICO_UI_BAND_POPUP,
                                                            .mode = PORTICO_UI_PLACE_EXACT,
                                                            .rect = {0, 0, 400, 200},
                                                            .transient = true,
                                                            .layout = {.box = {.id = "cover"}}})) {
        portico_ui_size(ui, 400, 200);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "cover"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(!clicked);
    OT_EXPECT(!pressed);

    /* frame 3: AT activation fires anyway */
    portico_ui_a11y_activate(ui, id);
    portico_ui_begin(ui, &IN0);
    clicked = portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"}).clicked;
    if (portico_ui_place_begin(ui, &(portico_ui_place_opts){.band = PORTICO_UI_BAND_POPUP,
                                                            .mode = PORTICO_UI_PLACE_EXACT,
                                                            .rect = {0, 0, 400, 200},
                                                            .transient = true,
                                                            .layout = {.box = {.id = "cover"}}})) {
        portico_ui_size(ui, 400, 200);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "cover"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(clicked);

    portico_ui_release(ui);
}

int main(void) {
    test_activate_fires_and_focuses();
    test_activate_unknown_id_dropped();
    test_activate_replaces_pending();
    test_activate_disabled_blocked();
    test_activate_bypasses_occlusion();
    return OT_REPORT();
}
