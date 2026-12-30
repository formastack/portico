/* test_state_style.c — widget state bits and per-instance styles (ADR-0058,
 * cascade amendments ADR-0061).
 */

#include "../../src/internal.h"
#include "../../src/render/drawlist.h"
#include "../../src/store/node.h"
#include "../../src/style/style.h"
#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static const portico_ui_input IN0 = {.display_size = {400, 200}, .dt_seconds = 0.016f};

/* ---- state bits through synthetic frames ---------------------------- */

static void test_hover_and_press_bits(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &IN0);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"});
    portico_ui_test_end(ui);

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){20, 20};
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"});
    uint32_t hover_state = portico_ui_get_response(ui).state;
    portico_ui_test_end(ui);
    OT_EXPECT(hover_state & PORTICO_UI_STATE_HOVERED);
    OT_EXPECT(!(hover_state & PORTICO_UI_STATE_PRESSED));
    OT_EXPECT(!(hover_state & PORTICO_UI_STATE_DISABLED));

    in = IN0;
    in.cursor = (optics_gfx_point){20, 20};
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"});
    uint32_t press_state = portico_ui_get_response(ui).state;
    portico_ui_test_end(ui);
    OT_EXPECT((press_state & PORTICO_UI_STATE_PRESSED) && (press_state & PORTICO_UI_STATE_HOVERED));

    portico_ui_release(ui);
}

static void test_disabled_bit_excludes_hover_and_press(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &IN0);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"});
    portico_ui_test_end(ui);

    portico_ui_input in = IN0;
    in.cursor = (optics_gfx_point){20, 20};
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK", .box = {.disabled = true}});
    uint32_t state = portico_ui_get_response(ui).state;
    portico_ui_test_end(ui);
    OT_EXPECT(state & PORTICO_UI_STATE_DISABLED);
    OT_EXPECT(!(state &
                (PORTICO_UI_STATE_HOVERED | PORTICO_UI_STATE_PRESSED | PORTICO_UI_STATE_FOCUSED)));

    portico_ui_release(ui);
}

static void test_focus_visible_is_keyboard_only(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* Frame 1: establish geometry and the tab order [A, B]. */
    portico_ui_begin(ui, &IN0);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_test_end(ui);

    /* Frame 2: Tab moves focus to A during portico_ui_end. */
    portico_ui_input in = IN0;
    in.keys[0] =
        (portico_ui_key_event){.key = PORTICO_UI_KEY_TAB, .pressed = true, .repeat = false};
    in.key_count = 1;
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_test_end(ui);

    /* Frame 3: A reports FOCUSED|FOCUS_VISIBLE (keyboard modality). */
    portico_ui_begin(ui, &IN0);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    uint32_t a_state = portico_ui_get_response(ui).state;
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    portico_ui_test_end(ui);
    OT_EXPECT(a_state & PORTICO_UI_STATE_FOCUSED);
    OT_EXPECT(a_state & PORTICO_UI_STATE_FOCUS_VISIBLE);

    /* Frame 4: a pointer press on B focuses it without FOCUS_VISIBLE. */
    in = IN0;
    in.cursor = (optics_gfx_point){20, 50};
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "B"});
    uint32_t b_state = portico_ui_get_response(ui).state;
    portico_ui_test_end(ui);
    OT_EXPECT(b_state & PORTICO_UI_STATE_FOCUSED);
    OT_EXPECT(!(b_state & PORTICO_UI_STATE_FOCUS_VISIBLE));
    OT_EXPECT(b_state & PORTICO_UI_STATE_PRESSED);

    portico_ui_release(ui);
}

static void test_widget_owned_bits(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    bool on = true;
    portico_ui_begin(ui, &IN0);
    portico_ui_selectable(ui, &(portico_ui_selectable_opts){.label = "Sel", .selected = true});
    uint32_t sel = portico_ui_get_response(ui).state;
    portico_ui_selectable(ui, &(portico_ui_selectable_opts){.label = "Unsel", .selected = false});
    uint32_t unsel = portico_ui_get_response(ui).state;
    portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){.label = "On", .value = &on});
    uint32_t toggle = portico_ui_get_response(ui).state;
    portico_ui_test_end(ui);

    OT_EXPECT(sel & PORTICO_UI_STATE_SELECTED);
    OT_EXPECT(!(unsel & PORTICO_UI_STATE_SELECTED));
    OT_EXPECT(toggle & PORTICO_UI_STATE_ACTIVE);

    portico_ui_release(ui);
}

/* ---- resolver: fallback, override, derivation, dim order ------------ */

static void test_resolver_null_instance_is_verbatim_theme(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_theme t = portico_ui_theme_dark();
    portico_ui_style_resolved r =
        portico_ui__style_resolve(ui, nullptr, &t,
                                  PORTICO_UI_STATE_HOVERED | PORTICO_UI_STATE_PRESSED |
                                      PORTICO_UI_STATE_FOCUSED | PORTICO_UI_STATE_DISABLED);
    OT_EXPECT(r.bg == t.color_bg);
    OT_EXPECT(r.bg_hover == t.color_hover);
    OT_EXPECT(r.bg_pressed == t.color_active);
    OT_EXPECT(r.fg == t.color_fg);
    OT_EXPECT(r.border == t.color_border);
    OT_EXPECT(r.accent == t.color_accent);
    OT_EXPECT(r.disabled == t.color_disabled);
    OT_EXPECT_NEAR(r.corner_radius, t.corner_radius, 0.0f);
    OT_EXPECT_NEAR(r.border_width, t.border_width, 0.0f);
    OT_EXPECT_NEAR(r.padding, t.padding, 0.0f);
    OT_EXPECT_NEAR(r.gap, t.gap, 0.0f);
    OT_EXPECT_NEAR(r.font_size, t.font_size, 0.0f);

    portico_ui_release(ui);
}

static void test_resolver_override_and_derivation(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_theme t = portico_ui_theme_dark();
    optics_gfx_color red = optics_gfx_color_rgba(0xc0, 0x20, 0x20, 0xff);

    portico_ui_style inst = portico_ui_style_init();
    inst.fields = PORTICO_UI_STYLE_BG | PORTICO_UI_STYLE_PADDING;
    inst.bg = red;
    inst.padding = 3.0f;

    portico_ui_style_resolved r =
        portico_ui__style_resolve(ui, &inst, &t, PORTICO_UI_STATE_HOVERED);
    OT_EXPECT(r.bg == red);
    OT_EXPECT(r.fg == t.color_fg);
    OT_EXPECT(r.accent == t.color_accent);
    OT_EXPECT_NEAR(r.padding, 3.0f, 0.0f);
    OT_EXPECT_NEAR(r.gap, t.gap, 0.0f);
    OT_EXPECT(r.bg_hover == portico_ui__lerp_color(red, t.color_fg, PORTICO_UI_STYLE_HOVER_LIFT));
    OT_EXPECT(r.bg_pressed ==
              portico_ui__lerp_color(red, t.color_fg, PORTICO_UI_STYLE_PRESSED_DEPTH));
    OT_EXPECT(r.bg_hover != t.color_hover);

    optics_gfx_color green = optics_gfx_color_rgba(0x20, 0xc0, 0x20, 0xff);
    inst.fields |= PORTICO_UI_STYLE_BG_HOVER;
    inst.bg_hover = green;
    r = portico_ui__style_resolve(ui, &inst, &t, PORTICO_UI_STATE_HOVERED);
    OT_EXPECT(r.bg_hover == green);
    OT_EXPECT(r.bg_pressed ==
              portico_ui__lerp_color(red, t.color_fg, PORTICO_UI_STYLE_PRESSED_DEPTH));

    portico_ui_release(ui);
}

static void test_resolver_disabled_dims_last(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    portico_ui_theme t = portico_ui_theme_dark();
    optics_gfx_color red = optics_gfx_color_rgba(0xc0, 0x20, 0x20, 0xff);

    portico_ui_style inst = portico_ui_style_init();
    inst.fields = PORTICO_UI_STYLE_BG;
    inst.bg = red;

    portico_ui_style_resolved en = portico_ui__style_resolve(ui, &inst, &t, 0);
    portico_ui_style_resolved dis = portico_ui__style_resolve(
        ui, &inst, &t,
        PORTICO_UI_STATE_DISABLED | PORTICO_UI_STATE_HOVERED | PORTICO_UI_STATE_PRESSED);

    OT_EXPECT(dis.bg ==
              portico_ui__lerp_color(en.bg, t.color_disabled, PORTICO_UI_STYLE_DISABLED_DIM));
    OT_EXPECT(dis.bg_hover ==
              portico_ui__lerp_color(en.bg_hover, t.color_disabled, PORTICO_UI_STYLE_DISABLED_DIM));
    OT_EXPECT(dis.bg_pressed == portico_ui__lerp_color(en.bg_pressed, t.color_disabled,
                                                       PORTICO_UI_STYLE_DISABLED_DIM));
    OT_EXPECT(dis.fg == t.color_fg);
    OT_EXPECT(dis.accent == t.color_accent);

    portico_ui_style_resolved a =
        portico_ui__style_resolve(ui, &inst, &t, PORTICO_UI_STATE_HOVERED);
    portico_ui_style_resolved b =
        portico_ui__style_resolve(ui, &inst, &t, PORTICO_UI_STATE_HOVERED);
    OT_EXPECT(memcmp(&a, &b, sizeof a) == 0);
    OT_EXPECT(inst.fields == PORTICO_UI_STYLE_BG);
    OT_EXPECT(inst.bg == red);

    portico_ui_release(ui);
}

static bool has_border_cmd(const portico_ui_node *n) {
    if (!n)
        return false;
    for (uint32_t i = 0; i < n->cmd_count; i++) {
        if (n->cmds[i].kind == PORTICO_UI_DRAW_BORDER)
            return true;
    }
    return false;
}

static void test_minimalist_theme_defaults_and_borders(void) {
    portico_ui_theme def = portico_ui_theme_default();
    portico_ui_theme dark = portico_ui_theme_dark();

    OT_EXPECT_NEAR(def.border_width, 0.0f, 0.0f);
    OT_EXPECT_NEAR(dark.border_width, 0.0f, 0.0f);
    OT_EXPECT_NEAR(def.focus_ring_width, 0.0f, 0.0f);
    OT_EXPECT_NEAR(dark.focus_ring_width, 0.0f, 0.0f);
    OT_EXPECT(def.color_hover == 0);
    OT_EXPECT(dark.color_hover == 0);

    /* Semantic surface tokens (ADR-0105) */
    OT_EXPECT(def.color_surface != 0);
    OT_EXPECT(def.color_surface_sunken != 0);
    OT_EXPECT(def.color_surface_elevated != 0);
    OT_EXPECT(dark.color_surface != 0);
    OT_EXPECT(dark.color_surface_sunken != 0);
    OT_EXPECT(dark.color_surface_elevated != 0);

    /* Status tones and the one overlay elevation are preset tokens; every
     * preset sets them, and a theme is taken literally (ADR-0196): a colour
     * the caller zeroes stays zero instead of being guessed at. */
    OT_EXPECT(def.color_success != 0 && def.color_warning != 0);
    OT_EXPECT(dark.color_success != 0 && dark.color_warning != 0);
    OT_EXPECT(def.shadow_overlay.blur > 0.0f && dark.shadow_overlay.blur > 0.0f);
    {
        portico_ui *tui = nullptr;
        OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &tui) == OPTICS_GFX_OK);
        portico_ui_theme literal = def;
        literal.color_success = 0;
        literal.color_warning = optics_gfx_color_rgba(0, 0, 0, 0);
        /* A transparent surface is a request, not a hole: it must survive. */
        literal.color_surface_sunken = optics_gfx_color_rgba(0, 0, 0, 0);
        portico_ui_set_theme(tui, literal);
        const portico_ui_theme got = portico_ui_get_theme(tui);
        OT_EXPECT(got.color_success == 0);
        OT_EXPECT(got.color_warning == 0);
        OT_EXPECT(got.color_surface_sunken == 0);
        portico_ui_release(tui);
    }

    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_input in = {.display_size = {800, 600}, .dt_seconds = 0.016f};

    /* Frame 1: default theme (minimalist, border_width = 0) */
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "btn1"});
    bool chk = false;
    portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){.label = "chk1", .value = &chk});
    char text_buf[32] = "hello";
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "tf1"}, .buf = text_buf, .cap = sizeof text_buf});
    portico_ui_test_end(ui);

    portico_ui_node *n_btn = portico_ui_find(ui, portico_ui_current_id(ui, "btn1"));
    portico_ui_node *n_chk = portico_ui_find(ui, portico_ui_current_id(ui, "chk1"));
    portico_ui_node *n_tf = portico_ui_find(ui, portico_ui_current_id(ui, "tf1"));

    OT_EXPECT(n_btn != nullptr);
    OT_EXPECT(!has_border_cmd(n_btn));
    /* Glyph-sized selection indicators (unchecked checkbox / radio) keep a
     * legible control outline even when theme.border_width == 0 (WCAG 1.4.11). */
    OT_EXPECT(n_chk != nullptr);
    OT_EXPECT(has_border_cmd(n_chk));
    OT_EXPECT(n_tf != nullptr);
    OT_EXPECT(!has_border_cmd(n_tf));

    /* Frame 2: opt-in bordered theme (border_width = 1.0) */
    portico_ui_theme bordered = dark;
    bordered.border_width = 1.0f;
    portico_ui_set_theme(ui, bordered);
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "btn1"});
    portico_ui_checkbox(ui, &(portico_ui_checkbox_opts){.label = "chk1", .value = &chk});
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "tf1"}, .buf = text_buf, .cap = sizeof text_buf});
    portico_ui_test_end(ui);

    n_btn = portico_ui_find(ui, portico_ui_current_id(ui, "btn1"));
    n_chk = portico_ui_find(ui, portico_ui_current_id(ui, "chk1"));
    n_tf = portico_ui_find(ui, portico_ui_current_id(ui, "tf1"));

    OT_EXPECT(n_btn != nullptr && has_border_cmd(n_btn));
    OT_EXPECT(n_chk != nullptr && has_border_cmd(n_chk));
    OT_EXPECT(n_tf != nullptr && has_border_cmd(n_tf));

    /* Frame 3: default minimalist theme with focused textedit -> no focus ring by default */
    portico_ui_set_theme(ui, dark);
    portico_ui_set_focus(ui, portico_ui_current_id(ui, "tf1"));
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "tf1"}, .buf = text_buf, .cap = sizeof text_buf});
    portico_ui_test_end(ui);

    n_tf = portico_ui_find(ui, portico_ui_current_id(ui, "tf1"));
    OT_EXPECT(n_tf != nullptr && !has_border_cmd(n_tf));

    /* Frame 4: opt-in focus ring -> emits focus outline on focused textedit */
    portico_ui_theme ringed = dark;
    ringed.focus_ring_width = 1.5f;
    portico_ui_set_theme(ui, ringed);
    portico_ui_set_focus(ui, portico_ui_current_id(ui, "tf1"));
    portico_ui_begin(ui, &in);
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "tf1"}, .buf = text_buf, .cap = sizeof text_buf});
    portico_ui_test_end(ui);

    n_tf = portico_ui_find(ui, portico_ui_current_id(ui, "tf1"));
    OT_EXPECT(n_tf != nullptr && has_border_cmd(n_tf));

    portico_ui_release(ui);
}

int main(void) {
    test_hover_and_press_bits();
    test_disabled_bit_excludes_hover_and_press();
    test_focus_visible_is_keyboard_only();
    test_widget_owned_bits();
    test_resolver_null_instance_is_verbatim_theme();
    test_resolver_override_and_derivation();
    test_resolver_disabled_dims_last();
    test_minimalist_theme_defaults_and_borders();
    return OT_REPORT();
}
