/* test_place_occlusion.c — a placed node in a higher band must swallow
 * interactions aimed at widgets beneath it, while its own children stay
 * interactive (ADR-0060: occlusion IS the hit-test order). */

#include "optics_test.h"
#include "ui_test.h"
#include <optics/gfx/canvas_cpu.h>
#include <portico/ui.h>
#include <string.h>

static const portico_ui_input IN0 = {.display_size = {400, 300}, .dt_seconds = 0.016f};

static portico_ui_place_opts card_opts(optics_gfx_rect rect) {
    return (portico_ui_place_opts){.band = PORTICO_UI_BAND_POPUP,
                                   .mode = PORTICO_UI_PLACE_EXACT,
                                   .rect = rect,
                                   .layout = {
                                       .box = {.id = "hover-card", .min_width = 260.0f},
                                       .padding = portico_ui_insets_all(10.0f),
                                       .gap = 4.0f,
                                       .bg = 0xFA20202Cu,
                                       .border = 0x12FFFFFFu,
                                       .border_width = 1.0f,
                                       .corner_radii = optics_gfx_corner_radii_uniform(12.0f),
                                       .cross = PORTICO_UI_STRETCH,
                                   }};
}

static void test_popup_card_occludes_base_widget(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool base_clicked = false;
    bool card_clicked = false;

    for (int frame = 0; frame < 4; ++frame) {
        portico_ui_input in = IN0;
        if (frame == 2)
            in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
        if (frame == 3)
            in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
        if (frame >= 2)
            in.cursor = (optics_gfx_point){40.0f, 40.0f};

        portico_ui_begin(ui, &in);

        /* base content: a button the card will cover */
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "covered playlist row"})
                .clicked)
            base_clicked = true;

        /* floating card over the same spot */
        portico_ui_place_opts opts = card_opts((optics_gfx_rect){20.0f, 20.0f, 260.0f, 0.0f});
        portico_ui_place_begin(ui, &opts);
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "card button"}).clicked)
            card_clicked = true;
        portico_ui_place_end(ui);

        portico_ui_test_end(ui);
    }

    OT_EXPECT(!base_clicked);
    OT_EXPECT(card_clicked);
    portico_ui_release(ui);
}

static portico_ui_place_opts popup_at(const char *id, optics_gfx_rect rect) {
    return (portico_ui_place_opts){.band = PORTICO_UI_BAND_POPUP,
                                   .mode = PORTICO_UI_PLACE_EXACT,
                                   .rect = rect,
                                   .layout = {.box = {.id = id},
                                              .padding = portico_ui_insets_all(8.0f),
                                              .bg = 0xFF202020u,
                                              .cross = PORTICO_UI_STRETCH}};
}

static void test_later_popup_occludes_earlier_same_band(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    const optics_gfx_rect R1 = {0, 0, 200, 200};
    const optics_gfx_rect R2 = {100, 0, 200, 200};

#define BUILD_TWO()                                                                                \
    do {                                                                                           \
        portico_ui_place_opts o1 = popup_at("first", R1);                                          \
        if (portico_ui_place_begin(ui, &o1)) {                                                     \
            (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "FirstBtn"});           \
            first_r = portico_ui_get_response(ui);                                                 \
            portico_ui_place_end(ui);                                                              \
        }                                                                                          \
        portico_ui_place_opts o2 = popup_at("second", R2);                                         \
        if (portico_ui_place_begin(ui, &o2)) {                                                     \
            (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "SecondBtn"});          \
            second_r = portico_ui_get_response(ui);                                                \
            portico_ui_place_end(ui);                                                              \
        }                                                                                          \
    } while (0)

    portico_ui_response first_r = {}, second_r = {};
    portico_ui_begin(ui, &IN0);
    BUILD_TWO();
    portico_ui_test_end(ui);

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){150, 20};
    portico_ui_begin(ui, &in);
    BUILD_TWO();
    portico_ui_test_end(ui);
    OT_EXPECT(!first_r.hovered);
    OT_EXPECT(second_r.hovered);

    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    BUILD_TWO();
    portico_ui_test_end(ui);
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    BUILD_TWO();
    portico_ui_test_end(ui);
    OT_EXPECT(!first_r.clicked);
    OT_EXPECT(second_r.clicked);

#undef BUILD_TWO
    portico_ui_release(ui);
}

int main(void) {
    test_popup_card_occludes_base_widget();
    test_later_popup_occludes_earlier_same_band();
    return OT_REPORT();
}
