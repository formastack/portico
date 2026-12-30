/* test_feedback.c — semantic interaction feedback channel (ADR-0213). */

#include "optics_test.h"
#include "ui_test.h"
#include <math.h>
#include <portico/ui.h>
#include <string.h>

static portico_ui_input make_input(float x, float y) {
    return (portico_ui_input){
        .cursor = {x, y},
        .display_size = {800.0f, 600.0f},
        .dt_seconds = 1.0f / 60.0f,
    };
}

static size_t drain_all(portico_ui *ui, portico_ui_feedback_event *buf, size_t cap) {
    size_t n = 0;
    portico_ui_feedback_event ev = {};
    while (portico_ui_take_feedback(ui, &ev)) {
        if (n < cap)
            buf[n] = ev;
        n++;
    }
    return n;
}

static void test_ring_semantics(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);

    portico_ui_feedback_event ev = {};
    OT_EXPECT(!portico_ui_take_feedback(ui, &ev));

    /* Inert arguments. */
    portico_ui_emit_feedback(nullptr,
                             &(portico_ui_feedback_opts){.kind = PORTICO_UI_FEEDBACK_CLICK});
    portico_ui_emit_feedback(ui, nullptr);
    portico_ui_emit_feedback(ui, &(portico_ui_feedback_opts){.kind = PORTICO_UI_FEEDBACK_NONE});
    portico_ui_emit_feedback(ui,
                             &(portico_ui_feedback_opts){.kind = (portico_ui_feedback_kind)999});
    OT_EXPECT(!portico_ui_take_feedback(nullptr, &ev));
    OT_EXPECT(!portico_ui_take_feedback(ui, nullptr));
    OT_EXPECT(!portico_ui_take_feedback(ui, &ev));

    /* FIFO order and custom payload preservation. */
    portico_ui_emit_feedback(ui, &(portico_ui_feedback_opts){
                                     .kind = PORTICO_UI_FEEDBACK_CUSTOM,
                                     .id = 42,
                                     .role = PORTICO_UI_ROLE_BUTTON,
                                     .tag = 7,
                                     .value = 0.75f,
                                 });
    portico_ui_emit_feedback(ui, &(portico_ui_feedback_opts){
                                     .kind = PORTICO_UI_FEEDBACK_CLICK,
                                     .id = 99,
                                 });

    portico_ui_stats stats = {};
    OT_EXPECT(portico_ui_get_stats(ui, &stats));
    OT_EXPECT(stats.pending_feedback == 2);

    OT_EXPECT(portico_ui_take_feedback(ui, &ev));
    OT_EXPECT(ev.kind == PORTICO_UI_FEEDBACK_CUSTOM);
    OT_EXPECT(ev.id == 42);
    OT_EXPECT(ev.role == PORTICO_UI_ROLE_BUTTON);
    OT_EXPECT(ev.tag == 7);
    OT_EXPECT(fabsf(ev.value - 0.75f) < 1e-5f);

    OT_EXPECT(portico_ui_take_feedback(ui, &ev));
    OT_EXPECT(ev.kind == PORTICO_UI_FEEDBACK_CLICK);
    OT_EXPECT(ev.id == 99);
    OT_EXPECT(!portico_ui_take_feedback(ui, &ev));

    /* Overflow drops oldest, preserves newest 32. */
    for (uint32_t i = 0; i < 40; i++) {
        portico_ui_emit_feedback(ui, &(portico_ui_feedback_opts){
                                         .kind = PORTICO_UI_FEEDBACK_CUSTOM,
                                         .tag = i,
                                     });
    }
    OT_EXPECT(portico_ui_get_stats(ui, &stats));
    OT_EXPECT(stats.pending_feedback == 32);
    OT_EXPECT(portico_ui_take_feedback(ui, &ev));
    OT_EXPECT(ev.tag == 8);
    uint32_t last_tag = ev.tag;
    size_t count = 1;
    while (portico_ui_take_feedback(ui, &ev)) {
        last_tag = ev.tag;
        count++;
    }
    OT_EXPECT(count == 32);
    OT_EXPECT(last_tag == 39);

    portico_ui_release(ui);
}

static void test_widget_interactions(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);

    bool checked = false;
    float slider_val = 0.0f;
    char text_buf[64] = "hello";
    optics_gfx_rect btn_rect = {};
    optics_gfx_rect chk_rect = {};
    optics_gfx_rect sld_rect = {};
    optics_gfx_rect txt_rect = {};
    optics_gfx_rect dis_rect = {};
    portico_ui_id btn_id = 0;
    portico_ui_id chk_id = 0;
    portico_ui_id sld_id = 0;
    portico_ui_id txt_id = 0;
    portico_ui_id dis_id = 0;

    /* Helper macro to build the same test scene each frame. */
#define BUILD_SCENE(in_val)                                                                        \
    do {                                                                                           \
        portico_ui_begin(ui, &(in_val));                                                           \
        portico_ui_column_begin(ui, &(portico_ui_layout_opts){.gap = 8.0f});                       \
        {                                                                                          \
            portico_ui_response r = portico_ui_button(                                             \
                ui,                                                                                \
                &(portico_ui_button_opts){.label = "Save", .box = {.width = 120, .height = 32}});  \
            btn_id = r.id;                                                                         \
            btn_rect = r.rect;                                                                     \
        }                                                                                          \
        {                                                                                          \
            portico_ui_response r = portico_ui_checkbox(                                           \
                ui, &(portico_ui_checkbox_opts){.label = "Enable", .value = &checked});            \
            chk_id = r.id;                                                                         \
            chk_rect = r.rect;                                                                     \
        }                                                                                          \
        {                                                                                          \
            portico_ui_response r = portico_ui_slider(ui, &(portico_ui_slider_opts){               \
                                                              .label = "Vol",                      \
                                                              .value = &slider_val,                \
                                                              .min = 0.0f,                         \
                                                              .max = 100.0f,                       \
                                                              .box = {.width = 200, .height = 32}, \
                                                          });                                      \
            sld_id = r.id;                                                                         \
            sld_rect = r.rect;                                                                     \
        }                                                                                          \
        {                                                                                          \
            portico_ui_response r =                                                                \
                portico_ui_textedit(ui, &(portico_ui_textedit_opts){                               \
                                            .box = {.id = "field", .width = 200, .height = 32},    \
                                            .buf = text_buf,                                       \
                                            .cap = sizeof text_buf,                                \
                                            .submit_on_enter = true,                               \
                                        });                                                        \
            txt_id = r.id;                                                                         \
            txt_rect = r.rect;                                                                     \
        }                                                                                          \
        {                                                                                          \
            portico_ui_response r =                                                                \
                portico_ui_button(ui, &(portico_ui_button_opts){                                   \
                                          .label = "Locked",                                       \
                                          .box = {.width = 120, .height = 32, .disabled = true},   \
                                      });                                                          \
            dis_id = r.id;                                                                         \
            dis_rect = r.rect;                                                                     \
        }                                                                                          \
        portico_ui_column_end(ui);                                                                 \
        portico_ui_test_end(ui);                                                                   \
    } while (0)

    /* Frame 1 & 2: warm up layout so prev_rect is populated for all widgets. */
    portico_ui_input in = make_input(-10.0f, -10.0f);
    BUILD_SCENE(in);
    BUILD_SCENE(in);
    portico_ui_feedback_event evs[16];
    OT_EXPECT(drain_all(ui, evs, 16) == 0);

    const float btn_x = btn_rect.x + btn_rect.w * 0.5f;
    const float btn_y = btn_rect.y + btn_rect.h * 0.5f;

    /* Hover enter fires once, not on subsequent steady hover frames. */
    in = make_input(btn_x, btn_y);
    BUILD_SCENE(in);
    OT_REQUIRE(drain_all(ui, evs, 16) == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_HOVER_ENTER);
    OT_EXPECT(evs[0].id == btn_id);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_BUTTON);

    BUILD_SCENE(in);
    OT_EXPECT(drain_all(ui, evs, 16) == 0);

    /* Press -> PRESS, then release -> CLICK. */
    in = make_input(btn_x, btn_y);
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    OT_REQUIRE(drain_all(ui, evs, 16) == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_PRESS);
    OT_EXPECT(evs[0].id == btn_id);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_BUTTON);

    in = make_input(btn_x, btn_y);
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    OT_REQUIRE(drain_all(ui, evs, 16) == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_CLICK);
    OT_EXPECT(evs[0].id == btn_id);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_BUTTON);

    /* Right-click -> SECONDARY_CLICK. */
    in = make_input(btn_x, btn_y);
    in.mouse_released[PORTICO_UI_MOUSE_RIGHT] = true;
    BUILD_SCENE(in);
    OT_REQUIRE(drain_all(ui, evs, 16) == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_SECONDARY_CLICK);
    OT_EXPECT(evs[0].id == btn_id);

    /* Overflow must advance the previous-frame boundary with the FIFO head.
     * The new checkbox click still upgrades to TOGGLE_ON exactly once. */
    for (uint32_t tag = 0; tag < 32; tag++)
        portico_ui_emit_feedback(ui, &(portico_ui_feedback_opts){
                                         .kind = PORTICO_UI_FEEDBACK_CUSTOM,
                                         .tag = tag,
                                     });
    const float chk_x = chk_rect.x + chk_rect.w * 0.5f;
    const float chk_y = chk_rect.y + chk_rect.h * 0.5f;
    in = make_input(chk_x, chk_y);
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    for (uint32_t tag = 3; tag < 32; tag++) {
        portico_ui_feedback_event prior = {};
        OT_REQUIRE(portico_ui_take_feedback(ui, &prior));
        OT_EXPECT(prior.kind == PORTICO_UI_FEEDBACK_CUSTOM);
        OT_EXPECT(prior.tag == tag);
    }
    size_t n = drain_all(ui, evs, 16);
    OT_REQUIRE(n == 3); /* HOVER_ENTER, PRESS, TOGGLE_ON */
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_HOVER_ENTER);
    OT_EXPECT(evs[1].kind == PORTICO_UI_FEEDBACK_PRESS);
    OT_EXPECT(evs[2].kind == PORTICO_UI_FEEDBACK_TOGGLE_ON);
    OT_EXPECT(evs[2].id == chk_id);
    OT_EXPECT(evs[2].role == PORTICO_UI_ROLE_CHECKBOX);
    OT_EXPECT(checked == true);

    /* Second click -> TOGGLE_OFF. */
    in = make_input(chk_x, chk_y);
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    OT_REQUIRE(n == 2); /* PRESS, TOGGLE_OFF */
    OT_EXPECT(evs[1].kind == PORTICO_UI_FEEDBACK_TOGGLE_OFF);
    OT_EXPECT(checked == false);

    /* A delayed consumer must still see the previous frame's event. The
     * slider only suppresses clicks produced by its own current interaction. */
    portico_ui_emit_feedback(ui, &(portico_ui_feedback_opts){
                                     .kind = PORTICO_UI_FEEDBACK_CLICK,
                                     .id = sld_id,
                                     .tag = 42,
                                 });
    in = make_input(-10.0f, -10.0f);
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    OT_REQUIRE(n == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_CLICK);
    OT_EXPECT(evs[0].tag == 42);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_NONE);

    /* Slider drag -> VALUE_CHANGE with normalized ratio. */
    const float sld_x = sld_rect.x + sld_rect.w * 0.75f;
    const float sld_y = sld_rect.y + sld_rect.h * 0.5f;
    in = make_input(sld_x, sld_y);
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    bool saw_value = false;
    for (size_t i = 0; i < n; i++) {
        if (evs[i].kind == PORTICO_UI_FEEDBACK_VALUE_CHANGE) {
            saw_value = true;
            OT_EXPECT(evs[i].id == sld_id);
            OT_EXPECT(evs[i].role == PORTICO_UI_ROLE_SLIDER);
            OT_EXPECT(evs[i].value > 0.5f && evs[i].value <= 1.0f);
        }
    }
    OT_EXPECT(saw_value);

    /* Release drag. */
    in = make_input(-10.0f, -10.0f);
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    (void)drain_all(ui, evs, 16);

    /* Tab moves focus -> FOCUS_MOVE with resolved role. */
    in = make_input(-10.0f, -10.0f);
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_TAB, .pressed = true};
    in.key_count = 1;
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    OT_REQUIRE(n == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_FOCUS_MOVE);
    OT_EXPECT(evs[0].id == txt_id);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_TEXTFIELD);

    /* Return in focused single-line textedit -> SUBMIT (upgrades CLICK, no double-fire). */
    in = make_input(-10.0f, -10.0f);
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_RETURN, .pressed = true};
    in.key_count = 1;
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    OT_REQUIRE(n == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_SUBMIT);
    OT_EXPECT(evs[0].id == txt_id);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_TEXTFIELD);

    /* Pressing disabled button -> REJECTED with PORTICO_UI_ROLE_BUTTON. */
    in = make_input(dis_rect.x + dis_rect.w * 0.5f, dis_rect.y + dis_rect.h * 0.5f);
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    OT_REQUIRE(n == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_REJECTED);
    OT_EXPECT(evs[0].id == dis_id);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_BUTTON);

    /* Typing Space inside a focused textedit must NOT emit a bogus CLICK. */
    portico_ui_set_focus(ui, txt_id);
    in = make_input(-10.0f, -10.0f);
    in.keys[0] = (portico_ui_key_event){.key = ' ', .pressed = true};
    in.key_count = 1;
    memcpy(in.text_utf8, " ", 2);
    BUILD_SCENE(in);
    OT_EXPECT(drain_all(ui, evs, 16) == 0);

    /* Releasing a slider drag inside the slider must NOT emit CLICK. */
    in = make_input(sld_x, sld_y);
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    (void)drain_all(ui, evs, 16);
    in = make_input(sld_x, sld_y);
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    for (size_t i = 0; i < n; i++)
        OT_EXPECT(evs[i].kind != PORTICO_UI_FEEDBACK_CLICK);

    /* Assistive-technology activation (ADR-0062) emits CLICK with resolved role. */
    portico_ui_a11y_activate(ui, btn_id);
    in = make_input(-10.0f, -10.0f);
    BUILD_SCENE(in);
    n = drain_all(ui, evs, 16);
    OT_REQUIRE(n == 1);
    OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_CLICK);
    OT_EXPECT(evs[0].id == btn_id);
    OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_BUTTON);

    (void)txt_rect;
#undef BUILD_SCENE
    portico_ui_release(ui);
}

static void test_role_override_and_mouse_button(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);

    optics_gfx_rect mid_rect = {};
    portico_ui_id mid_id = 0;

    for (int f = 0; f < 2; f++) {
        portico_ui_input in = make_input(-10.0f, -10.0f);
        portico_ui_begin(ui, &in);
        portico_ui_response r = portico_ui_button(ui, &(portico_ui_button_opts){
                                                          .label = "Mid",
                                                          .mouse_button = PORTICO_UI_MOUSE_MIDDLE,
                                                          .box = {.width = 120, .height = 32},
                                                      });
        portico_ui_a11y(ui, &(portico_ui_a11y_desc){.role = PORTICO_UI_ROLE_MENUITEM});
        mid_id = r.id;
        mid_rect = r.rect;
        portico_ui_test_end(ui);
    }
    portico_ui_feedback_event evs[8];
    (void)drain_all(ui, evs, 8);

    const float mx = mid_rect.x + mid_rect.w * 0.5f;
    const float my = mid_rect.y + mid_rect.h * 0.5f;

    /* Left-click on a middle-button control must NOT emit CLICK. */
    {
        portico_ui_input in = make_input(mx, my);
        in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
        in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
        portico_ui_begin(ui, &in);
        (void)portico_ui_button(ui, &(portico_ui_button_opts){
                                        .label = "Mid",
                                        .mouse_button = PORTICO_UI_MOUSE_MIDDLE,
                                        .box = {.width = 120, .height = 32},
                                    });
        portico_ui_a11y(ui, &(portico_ui_a11y_desc){.role = PORTICO_UI_ROLE_MENUITEM});
        portico_ui_test_end(ui);
        size_t n = drain_all(ui, evs, 8);
        for (size_t i = 0; i < n; i++)
            OT_EXPECT(evs[i].kind != PORTICO_UI_FEEDBACK_CLICK);
    }

    /* Middle-click emits CLICK with the portico_ui_a11y() overridden MENUITEM role. */
    {
        portico_ui_input in = make_input(mx, my);
        in.mouse_released[PORTICO_UI_MOUSE_MIDDLE] = true;
        portico_ui_begin(ui, &in);
        (void)portico_ui_button(ui, &(portico_ui_button_opts){
                                        .label = "Mid",
                                        .mouse_button = PORTICO_UI_MOUSE_MIDDLE,
                                        .box = {.width = 120, .height = 32},
                                    });
        portico_ui_a11y(ui, &(portico_ui_a11y_desc){.role = PORTICO_UI_ROLE_MENUITEM});
        portico_ui_test_end(ui);
        size_t n = drain_all(ui, evs, 8);
        OT_REQUIRE(n == 1);
        OT_EXPECT(evs[0].kind == PORTICO_UI_FEEDBACK_CLICK);
        OT_EXPECT(evs[0].id == mid_id);
        OT_EXPECT(evs[0].role == PORTICO_UI_ROLE_MENUITEM);
    }

    portico_ui_release(ui);
}

int main(void) {
    test_ring_semantics();
    test_widget_interactions();
    test_role_override_and_mouse_button();
    return OT_REPORT();
}
