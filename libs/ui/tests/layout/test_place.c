/* test_place.c — transient placed nodes (ADR-0060): open/close persistence,
 * begin gating, anchored placement (with flip), band-order occlusion of base
 * widgets, click-outside and Escape dismissal, and centered placement. */

#include "optics_test.h"
#include "ui_test.h"
#include <optics/gfx/canvas_cpu.h>
#include <portico/ui.h>

static const portico_ui_input ZERO_IN = {.display_size = {400, 300}, .dt_seconds = 0.016f};

static const portico_ui_place_opts POPUP_AT_ZERO = {
    .band = PORTICO_UI_BAND_POPUP,
    .mode = PORTICO_UI_PLACE_ANCHORED,
    .rect = {0, 0, 0, 0},
    .transient = true,
};

static portico_ui_place_opts anchored(const char *id, optics_gfx_rect anchor, float pad,
                                      float min_width) {
    portico_ui_place_opts o = POPUP_AT_ZERO;
    o.layout.box.id = id;
    o.rect = anchor;
    o.layout.padding = portico_ui_insets_all(pad);
    o.layout.box.min_width = min_width;
    return o;
}

static void test_open_close_persist(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    const portico_ui_id before = portico_ui_current_id(ui, "menu");
    OT_EXPECT(!portico_ui_place_is_open(ui, "menu"));
    portico_ui_place_open(ui, "menu");

    portico_ui_begin(ui, &ZERO_IN);
    OT_EXPECT(before == portico_ui_current_id(ui, "menu"));
    OT_EXPECT(portico_ui_place_is_open(ui, "menu") == true);
    portico_ui_test_end(ui);

    /* persists across frames */
    portico_ui_begin(ui, &ZERO_IN);
    OT_EXPECT(portico_ui_place_is_open(ui, "menu") == true);
    portico_ui_place_close(ui, "menu");
    OT_EXPECT(portico_ui_place_is_open(ui, "menu") == false);
    portico_ui_test_end(ui);

    portico_ui_release(ui);
}

/* The body only enters when the transient node is currently open. */
static void test_begin_gated_by_open_state(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    int body_runs = 0;
    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_opts o1 = anchored("m", (optics_gfx_rect){10, 10, 50, 20}, 4, 80);
    if (portico_ui_place_begin(ui, &o1)) {
        body_runs++;
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(body_runs == 0); /* closed → skipped */

    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "m");
    portico_ui_place_opts o2 = anchored("m", (optics_gfx_rect){10, 10, 50, 20}, 4, 80);
    if (portico_ui_place_begin(ui, &o2)) {
        body_runs++;
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "item"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(body_runs == 1); /* open → entered */

    portico_ui_release(ui);
}

static void test_open_place_reports_hover_for_its_whole_surface(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "hover-card");
    portico_ui_place_opts o = anchored("hover-card", (optics_gfx_rect){40, 40, 40, 20}, 12, 100);
    if (portico_ui_place_begin(ui, &o)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "value"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);

    portico_ui_input hover = ZERO_IN;
    hover.cursor = (optics_gfx_point){50, 75};
    portico_ui_begin(ui, &hover);
    OT_EXPECT(portico_ui_place_hovered(ui, "hover-card"));
    if (portico_ui_place_begin(ui, &o)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "value"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);

    portico_ui_place_close(ui, "hover-card");
    OT_EXPECT(!portico_ui_place_hovered(ui, "hover-card"));
    portico_ui_release(ui);
}

/* Anchored placement: by default, below the anchor; flips above when
 * there's no room. */
static void test_anchor_placement_and_flip(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    optics_gfx_rect bounds_below = {0, 0, 0, 0};
    optics_gfx_rect bounds_flip = {0, 0, 0, 0};

    /* Anchor near the top: the popup drops below it. Two frames so the
     * child's prev_rect settles, then read placement through it. */
    portico_ui_place_opts o_top = anchored("ov", (optics_gfx_rect){50, 20, 100, 24}, 6, 100);
    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "ov");
    if (portico_ui_place_begin(ui, &o_top)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row1"});
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row2"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    portico_ui_begin(ui, &ZERO_IN);
    if (portico_ui_place_begin(ui, &o_top)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row1"});
        bounds_below = portico_ui_get_response(ui).rect; /* row1's prev_rect */
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row2"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(bounds_below.y >= 44.0f); /* below the anchor (20+24=44) */

    /* Now anchor at the bottom; the popup should flip ABOVE. */
    optics_gfx_rect anchor_bot = {50, 280, 100, 18}; /* y+h = 298 (near 300 bottom) */
    portico_ui_place_opts o_bot = anchored("ov2", anchor_bot, 6, 100);
    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "ov2");
    if (portico_ui_place_begin(ui, &o_bot)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row1-bot"});
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row2-bot"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    portico_ui_begin(ui, &ZERO_IN);
    if (portico_ui_place_begin(ui, &o_bot)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row1-bot"});
        bounds_flip = portico_ui_get_response(ui).rect;
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "row2-bot"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(bounds_flip.y < anchor_bot.y); /* flipped above */

    portico_ui_release(ui);
}

/* Occlusion IS the hit-test order: a base widget under a POPUP-band node
 * is not hovered/clicked. */
static void test_higher_band_blocks_base(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_place_opts cover = anchored("cov", (optics_gfx_rect){0, 0, 200, 200}, 8, 200);
    cover.layout.bg = optics_gfx_color_rgba(0, 0, 0, 255);

    /* Frame 1: build base button + open popup covering it. */
    portico_ui_begin(ui, &ZERO_IN);
    (void)portico_ui_button(
        ui, &(portico_ui_button_opts){.label = "Base"}); /* hidden under the popup */
    portico_ui_place_open(ui, "cov");
    if (portico_ui_place_begin(ui, &cover)) {
        (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "Top"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);

    /* Frame 2: layout is settled. Press inside the popup area. The
     * base button must NOT report a click. */
    portico_ui_input in = ZERO_IN;
    in.cursor = (optics_gfx_point){30, 30};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    bool base_clicked = portico_ui_button(ui, &(portico_ui_button_opts){.label = "Base"}).clicked;
    if (portico_ui_place_begin(ui, &cover)) {
        (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "Top"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(base_clicked == false); /* occluded by the POPUP band */

    portico_ui_release(ui);
}

/* Click outside an open transient closes it (with a same-frame grace). */
static void test_click_outside_dismisses(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_place_opts o = anchored("m", (optics_gfx_rect){100, 100, 80, 24}, 4, 100);
    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "m");
    if (portico_ui_place_begin(ui, &o)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "a"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_place_is_open(ui, "m") == true);

    /* Frame 2: previous frame's open_frame < current frame, so the grace
     * no longer applies; the outside press closes. */
    portico_ui_input in = ZERO_IN;
    in.cursor = (optics_gfx_point){5, 5};
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    portico_ui_place_opts o_zero = anchored("m", (optics_gfx_rect){100, 100, 80, 24}, 4, 0);
    if (portico_ui_place_begin(ui, &o_zero)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "a"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_place_is_open(ui, "m") == false); /* dismissed */

    portico_ui_release(ui);
}

/* Escape closes the top open transient. */
static void test_escape_dismisses_top(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "a");
    portico_ui_place_open(ui, "b");
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_place_is_open(ui, "a"));
    OT_EXPECT(portico_ui_place_is_open(ui, "b"));

    portico_ui_input in = ZERO_IN;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_ESCAPE, .pressed = true};
    portico_ui_begin(ui, &in);
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_place_is_open(ui, "b") == false); /* top closed */
    OT_EXPECT(portico_ui_place_is_open(ui, "a") == true);  /* below stays */

    portico_ui_release(ui);
}

/* A CENTERED placed node resolves to the middle of the display (the modal
 * content path). */
static void test_centered_on_display(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "m");
    if (portico_ui_place_begin(
            ui, &(portico_ui_place_opts){.band = PORTICO_UI_BAND_MODAL,
                                         .mode = PORTICO_UI_PLACE_CENTERED,
                                         .layout = {.box = {.id = "m", .min_width = 200}},
                                         .transient = true})) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "body"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);

    portico_ui_node *content = portico_ui_find(ui, portico_ui_current_id(ui, "m"));
    OT_EXPECT(content != nullptr);
    optics_gfx_rect r = portico_ui_node_bounds(content);
    OT_EXPECT_NEAR(r.x + r.w * 0.5f, 200.0f, 0.01f); /* centred in 400 */
    OT_EXPECT_NEAR(r.y + r.h * 0.5f, 150.0f, 0.01f); /* centred in 300 */
    OT_EXPECT_NEAR(r.w, 200.0f, 0.01f);              /* min_width fixed the width */

    portico_ui_release(ui);
}

/* A placed node keeps its parent chain in the one tree: it appears in the
 * a11y walk under its real semantic ancestor, not bolted onto the root. */
static void test_placed_node_parents_into_tree(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "pp");
    portico_ui_place_opts o = anchored("pp", (optics_gfx_rect){10, 10, 40, 20}, 4, 60);
    if (portico_ui_place_begin(ui, &o)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "inside"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);

    /* The placed node is a child of the implicit root container in the
     * tree (its declaration site), and its children hang under it. */
    portico_ui_node *root = portico_ui_root(ui);
    OT_EXPECT(root != nullptr);
    portico_ui_node *popup = portico_ui_find(ui, portico_ui_current_id(ui, "pp"));
    OT_EXPECT(popup != nullptr);
    OT_EXPECT(portico_ui_node_parent(popup) == root);
    portico_ui_node *label = portico_ui_node_first_child(popup);
    OT_EXPECT(label != nullptr);
    OT_EXPECT(portico_ui_node_parent(label) == popup);

    portico_ui_release(ui);
}

static void test_placed_per_corner_radii_renders_and_damages(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    optics_gfx_canvas *canvas = nullptr;
    OT_EXPECT(
        optics_gfx_canvas_create(&(optics_gfx_canvas_desc){.type = OPTICS_GFX_TYPE_CANVAS_DESC,
                                                           .backend = OPTICS_GFX_CANVAS_BACKEND_CPU,
                                                           .scale = 1,
                                                           .width = 64,
                                                           .height = 64},
                                 &canvas) == OPTICS_GFX_OK);

    portico_ui_input in = {.display_size = {64, 64}, .dt_seconds = 0.016f};
    portico_ui_place_opts opts = {.band = PORTICO_UI_BAND_CHROME,
                                  .mode = PORTICO_UI_PLACE_EXACT,
                                  .rect = {0, 0, 22, 22},
                                  .transient = false,
                                  .layout = {
                                      .box = {.id = "corner"},
                                      .bg = optics_gfx_color_rgba(255, 255, 255, 255),
                                      .corner_radii = optics_gfx_corner_radii_all(0, 0, 22, 0),
                                      .corner_curvature = 0.6f,
                                  }};

    portico_ui_begin(ui, &in);
    if (portico_ui_place_begin(ui, &opts))
        portico_ui_place_end(ui);
    portico_ui_end(ui);

    portico_ui_scene_snapshot *snap = nullptr;
    OT_EXPECT(portico_ui_snapshot_create(ui, &snap) == OPTICS_GFX_OK);
    optics_gfx_color clear = 0;
    OT_EXPECT(optics_gfx_canvas_begin(
                  canvas, &(optics_gfx_canvas_pass_desc){.type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                         .clear_color = &clear}) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_submit(snap, canvas) == OPTICS_GFX_OK);
    OT_EXPECT(optics_gfx_canvas_end(canvas) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(ui, snap) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(snap);

    uint32_t stride = 0;
    const uint8_t *px = optics_gfx_canvas_read_pixels(canvas, nullptr, nullptr, &stride);
    OT_EXPECT(px != nullptr);
    /* Crisp 90° top-left vertex is opaque; interior is opaque; bottom-right
     * outside the quarter-squircle is transparent; nothing leaks past 22x22. */
    OT_EXPECT(px[0 * stride + 0 * 4 + 3] == 255);
    OT_EXPECT(px[8 * stride + 8 * 4 + 3] == 255);
    OT_EXPECT(px[21 * stride + 21 * 4 + 3] == 0);
    OT_EXPECT(px[0 * stride + 24 * 4 + 3] == 0);
    OT_EXPECT(px[24 * stride + 0 * 4 + 3] == 0);

    /* Mutating corner_radii invalidates cmd_hash and emits UI damage. */
    opts.layout.corner_radii = optics_gfx_corner_radii_all(0, 0, 12, 0);
    portico_ui_begin(ui, &in);
    if (portico_ui_place_begin(ui, &opts))
        portico_ui_place_end(ui);
    portico_ui_end(ui);
    optics_gfx_rect dmg[4] = {};
    OT_EXPECT(portico_ui_damage_rects(ui, &(portico_ui_damage_opts){.rects = dmg, .capacity = 4}) >
              0);

    optics_gfx_canvas_release(canvas);
    portico_ui_release(ui);
}

/* Centered anchor_align centres a wider popup over a narrow trigger while
 * keeping place_rect equal to the trigger so clicking an adjacent sibling
 * dismisses the popup rather than matching hit_anchor. */
static void test_anchor_align_center_preserves_trigger_hit_box(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    optics_gfx_rect trigger = {180.0f, 250.0f, 32.0f, 28.0f};
    portico_ui_place_opts opts = {
        .band = PORTICO_UI_BAND_POPUP,
        .mode = PORTICO_UI_PLACE_ANCHORED,
        .anchor_align = PORTICO_UI_CENTER,
        .rect = trigger,
        .transient = true,
        .layout = {.box = {.id = "pop", .min_width = 104.0f}},
    };

    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "pop");
    if (portico_ui_place_begin(ui, &opts)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "1x"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);

    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "pop"));
    OT_EXPECT(n != nullptr);
    optics_gfx_rect b = portico_ui_node_bounds(n);
    /* Centered over trigger [180..212] (mid 196): popup [144..248]. */
    OT_EXPECT_NEAR(b.x + b.w * 0.5f, trigger.x + trigger.w * 0.5f, 0.01f);

    /* Pressing an adjacent sibling at x=224 (within popup's horizontal span
     * [144..248] but outside trigger [180..212] and below popup) must dismiss. */
    portico_ui_input press_sibling = ZERO_IN;
    press_sibling.cursor = (optics_gfx_point){224.0f, 264.0f};
    press_sibling.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &press_sibling);
    if (portico_ui_place_begin(ui, &opts)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "1x"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_place_is_open(ui, "pop") == false);

    /* END alignment aligns the popup's right edge with the trigger's right edge
     * (212 - 104 = 108) and clamps to the display edge when near x=0. */
    opts.anchor_align = PORTICO_UI_END;
    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_open(ui, "pop");
    if (portico_ui_place_begin(ui, &opts)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "1x"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    n = portico_ui_find(ui, portico_ui_current_id(ui, "pop"));
    OT_EXPECT(n != nullptr);
    b = portico_ui_node_bounds(n);
    OT_EXPECT_NEAR(b.x + b.w, trigger.x + trigger.w, 0.01f);

    /* CENTER alignment near the left display edge clamps to x=0 rather than
     * spilling off-screen. */
    opts.anchor_align = PORTICO_UI_CENTER;
    opts.rect = (optics_gfx_rect){4.0f, 250.0f, 24.0f, 28.0f};
    portico_ui_begin(ui, &ZERO_IN);
    if (portico_ui_place_begin(ui, &opts)) {
        portico_ui_label(ui, &(portico_ui_label_opts){.text = "1x"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    n = portico_ui_find(ui, portico_ui_current_id(ui, "pop"));
    OT_EXPECT(n != nullptr);
    b = portico_ui_node_bounds(n);
    OT_EXPECT_NEAR(b.x, 0.0f, 0.01f);

    portico_ui_release(ui);
}

/* Unclamped placement allows off-canvas sheets/curtains to translate smoothly
 * past display edges without being snapped back into the viewport, while
 * default (unclamped = false) preserves the popup keep-in-bounds contract. */
static void test_unclamped_exact_allows_off_canvas_translation(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* Default EXACT with full-height rect shifted down by 180px clamps to y=0. */
    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_place_opts clamped_opts = {
        .layout = {.box = {.id = "clamped-sheet", .width = 400.0f, .height = 300.0f}},
        .band = PORTICO_UI_BAND_CHROME,
        .mode = PORTICO_UI_PLACE_EXACT,
        .rect = {0.0f, 180.0f, 400.0f, 300.0f},
        .interactive = true,
    };
    if (portico_ui_place_begin(ui, &clamped_opts)) {
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);

    const portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, "clamped-sheet"));
    OT_EXPECT(n != nullptr);
    optics_gfx_rect b = portico_ui_node_bounds(n);
    OT_EXPECT_NEAR(b.y, 0.0f, 0.01f);
    OT_EXPECT_NEAR(b.h, 300.0f, 0.01f);

    /* Unclamped EXACT keeps y=180 and full height 300 across the bottom edge,
     * and also supports negative coordinates for top/left drawers. */
    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_clip_begin(ui, &(portico_ui_clip_opts){.rect = {0.0f, 0.0f, 400.0f, 300.0f}});
    portico_ui_place_opts sheet_opts = {
        .layout = {.box = {.id = "curtain", .width = 400.0f, .height = 300.0f}},
        .band = PORTICO_UI_BAND_CHROME,
        .mode = PORTICO_UI_PLACE_EXACT,
        .rect = {0.0f, 180.0f, 400.0f, 300.0f},
        .interactive = true,
        .unclamped = true,
    };
    if (portico_ui_place_begin(ui, &sheet_opts)) {
        portico_ui_place_end(ui);
    }
    portico_ui_place_opts drawer_opts = {
        .layout = {.box = {.id = "left-drawer", .width = 200.0f, .height = 300.0f}},
        .band = PORTICO_UI_BAND_CHROME,
        .mode = PORTICO_UI_PLACE_EXACT,
        .rect = {-120.0f, -40.0f, 200.0f, 300.0f},
        .interactive = true,
        .unclamped = true,
    };
    if (portico_ui_place_begin(ui, &drawer_opts)) {
        portico_ui_place_end(ui);
    }
    portico_ui_clip_end(ui);
    portico_ui_test_end(ui);

    n = portico_ui_find(ui, portico_ui_current_id(ui, "curtain"));
    OT_EXPECT(n != nullptr);
    b = portico_ui_node_bounds(n);
    OT_EXPECT_NEAR(b.x, 0.0f, 0.01f);
    OT_EXPECT_NEAR(b.y, 180.0f, 0.01f);
    OT_EXPECT_NEAR(b.w, 400.0f, 0.01f);
    OT_EXPECT_NEAR(b.h, 300.0f, 0.01f);

    n = portico_ui_find(ui, portico_ui_current_id(ui, "left-drawer"));
    OT_EXPECT(n != nullptr);
    b = portico_ui_node_bounds(n);
    OT_EXPECT_NEAR(b.x, -120.0f, 0.01f);
    OT_EXPECT_NEAR(b.y, -40.0f, 0.01f);
    OT_EXPECT_NEAR(b.w, 200.0f, 0.01f);
    OT_EXPECT_NEAR(b.h, 300.0f, 0.01f);

    /* Hit-testing above the rising curtain (y=50 < 180) reaches the base button;
     * inside the visible curtain (y=220 >= 180) it is occluded by the curtain. */
    portico_ui_input press_above = ZERO_IN;
    press_above.cursor = (optics_gfx_point){50.0f, 50.0f};
    press_above.mouse_down[0] = true;
    press_above.mouse_pressed[0] = true;

    portico_ui_input release_above = ZERO_IN;
    release_above.cursor = (optics_gfx_point){50.0f, 50.0f};
    release_above.mouse_released[0] = true;

    portico_ui_input press_covered = ZERO_IN;
    press_covered.cursor = (optics_gfx_point){50.0f, 220.0f};
    press_covered.mouse_down[0] = true;
    press_covered.mouse_pressed[0] = true;

    portico_ui_input release_covered = ZERO_IN;
    release_covered.cursor = (optics_gfx_point){50.0f, 220.0f};
    release_covered.mouse_released[0] = true;

    const portico_ui_input *frames[5] = {
        &ZERO_IN, &press_above, &release_above, &press_covered, &release_covered,
    };
    bool above_clicked = false;
    bool covered_clicked = false;
    for (int f = 0; f < 5; f++) {
        portico_ui_begin(ui, frames[f]);
        portico_ui_column_begin(ui,
                                &(portico_ui_layout_opts){.box = {.width = 400, .height = 300}});
        if (portico_ui_button(
                ui, &(portico_ui_button_opts){.box = {.id = "base-top", .width = 100, .height = 80},
                                              .label = "Top"})
                .clicked) {
            above_clicked = true;
        }
        portico_ui_spacer(ui, 120.0f);
        if (portico_ui_button(
                ui, &(portico_ui_button_opts){.box = {.id = "base-bot", .width = 100, .height = 80},
                                              .label = "Bot"})
                .clicked) {
            covered_clicked = true;
        }
        portico_ui_column_end(ui);
        portico_ui_clip_begin(ui, &(portico_ui_clip_opts){.rect = {0.0f, 0.0f, 400.0f, 300.0f}});
        if (portico_ui_place_begin(ui, &sheet_opts)) {
            portico_ui_place_end(ui);
        }
        portico_ui_clip_end(ui);
        portico_ui_test_end(ui);
    }
    OT_EXPECT(above_clicked);
    OT_EXPECT(!covered_clicked);

    portico_ui_release(ui);
}

/* PORTICO_UI_PLACE_TOOLTIP drops below its anchor with a gap, flips above when
 * bottom space is insufficient, honors anchor_align, and clamps inside the
 * placement area with breathing margin (ADR-0229). */
static void test_tooltip_place_mode_flip_align_and_clamp(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* Case 1: mid-screen anchor, CENTER aligned -> below with 6px gap. */
    const optics_gfx_rect mid_anchor = {180.0f, 80.0f, 40.0f, 24.0f};
    portico_ui_begin(ui, &ZERO_IN);
    if (portico_ui_place_begin(
            ui, &(portico_ui_place_opts){
                    .band = PORTICO_UI_BAND_TOOLTIP,
                    .mode = PORTICO_UI_PLACE_TOOLTIP,
                    .anchor_align = PORTICO_UI_CENTER,
                    .rect = mid_anchor,
                    .layout = {.box = {.id = "tip-mid", .width = 100.0f, .height = 24.0f}}}))
        portico_ui_place_end(ui);
    portico_ui_test_end(ui);
    optics_gfx_rect r =
        portico_ui_node_bounds(portico_ui_find(ui, portico_ui_current_id(ui, "tip-mid")));
    OT_EXPECT_NEAR(r.x, 150.0f, 0.01f); /* centered over [180..220] */
    OT_EXPECT_NEAR(r.y, 110.0f, 0.01f); /* 80 + 24 + 6 */

    /* Case 2: bottom-right corner anchor -> flips above and clamps with 6px margin. */
    const optics_gfx_rect corner_anchor = {370.0f, 272.0f, 24.0f, 24.0f};
    portico_ui_begin(ui, &ZERO_IN);
    if (portico_ui_place_begin(
            ui, &(portico_ui_place_opts){
                    .band = PORTICO_UI_BAND_TOOLTIP,
                    .mode = PORTICO_UI_PLACE_TOOLTIP,
                    .anchor_align = PORTICO_UI_CENTER,
                    .rect = corner_anchor,
                    .layout = {.box = {.id = "tip-corner", .width = 120.0f, .height = 26.0f}}}))
        portico_ui_place_end(ui);
    portico_ui_test_end(ui);
    r = portico_ui_node_bounds(portico_ui_find(ui, portico_ui_current_id(ui, "tip-corner")));
    OT_EXPECT_NEAR(r.x, 274.0f, 0.01f); /* 400 - 6 - 120 */
    OT_EXPECT_NEAR(r.y, 240.0f, 0.01f); /* 272 - 6 - 26 */

    /* Case 3: PORTICO_UI_END alignment + explicit place_bounds clamp. */
    const optics_gfx_rect bounds = {50.0f, 40.0f, 200.0f, 100.0f};
    const optics_gfx_rect edge_anchor = {210.0f, 118.0f, 30.0f, 20.0f};
    portico_ui_begin(ui, &ZERO_IN);
    if (portico_ui_place_begin(
            ui, &(portico_ui_place_opts){
                    .band = PORTICO_UI_BAND_TOOLTIP,
                    .mode = PORTICO_UI_PLACE_TOOLTIP,
                    .anchor_align = PORTICO_UI_END,
                    .rect = edge_anchor,
                    .bounds = bounds,
                    .layout = {.box = {.id = "tip-bounds", .width = 90.0f, .height = 24.0f}}}))
        portico_ui_place_end(ui);
    portico_ui_test_end(ui);
    r = portico_ui_node_bounds(portico_ui_find(ui, portico_ui_current_id(ui, "tip-bounds")));
    OT_EXPECT_NEAR(r.x, 150.0f, 0.01f); /* END-aligned to 210+30=240 -> 150 (within [56..244]) */
    OT_EXPECT_NEAR(r.y, 88.0f, 0.01f);  /* flipped above inside bounds: 118 - 6 - 24 */

    portico_ui_release(ui);
}

/* PORTICO_UI_PLACE_BACKDROP fills the resolved placement area (display or bounds). */
static void test_backdrop_place_mode_fills_area(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &ZERO_IN);
    if (portico_ui_place_begin(ui, &(portico_ui_place_opts){.band = PORTICO_UI_BAND_BACKDROP,
                                                            .mode = PORTICO_UI_PLACE_BACKDROP,
                                                            .layout = {.box = {.id = "bd-full"}}}))
        portico_ui_place_end(ui);
    if (portico_ui_place_begin(ui,
                               &(portico_ui_place_opts){.band = PORTICO_UI_BAND_BACKDROP,
                                                        .mode = PORTICO_UI_PLACE_BACKDROP,
                                                        .bounds = {20.0f, 30.0f, 160.0f, 120.0f},
                                                        .layout = {.box = {.id = "bd-sub"}}}))
        portico_ui_place_end(ui);
    portico_ui_test_end(ui);

    optics_gfx_rect full =
        portico_ui_node_bounds(portico_ui_find(ui, portico_ui_current_id(ui, "bd-full")));
    OT_EXPECT_NEAR(full.x, 0.0f, 0.01f);
    OT_EXPECT_NEAR(full.y, 0.0f, 0.01f);
    OT_EXPECT_NEAR(full.w, 400.0f, 0.01f);
    OT_EXPECT_NEAR(full.h, 300.0f, 0.01f);

    optics_gfx_rect sub =
        portico_ui_node_bounds(portico_ui_find(ui, portico_ui_current_id(ui, "bd-sub")));
    OT_EXPECT_NEAR(sub.x, 20.0f, 0.01f);
    OT_EXPECT_NEAR(sub.y, 30.0f, 0.01f);
    OT_EXPECT_NEAR(sub.w, 160.0f, 0.01f);
    OT_EXPECT_NEAR(sub.h, 120.0f, 0.01f);

    portico_ui_release(ui);
}

/* Cross-parent duplicate IDs in one frame must be reported and rejected
 * without corrupting child lists or overflowing snapshot metadata. */
static void test_cross_parent_duplicate_id_is_rejected(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &ZERO_IN);
    portico_ui_push_id(ui, "shared_scope");
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.id = "col_a"}});
    portico_ui_pop_id(ui);
    portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "dup"}, .label = "First"});
    portico_ui_column_end(ui);

    portico_ui_push_id(ui, "shared_scope");
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.id = "col_b"}});
    portico_ui_pop_id(ui);
    portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "dup"}, .label = "Second"});
    portico_ui_column_end(ui);
    portico_ui_end(ui);

    portico_ui_stats st = {};
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    OT_EXPECT(st.duplicate_count == 1);
    portico_ui_scene_snapshot *snap = nullptr;
    OT_EXPECT(portico_ui_snapshot_create(ui, &snap) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(ui, snap) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(snap);
    portico_ui_release(ui);
}

/* PORTICO_UI_BAND_MODAL traps Tab focus within the modal body (ADR-0039). */
static void test_modal_band_traps_tab_focus(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_id bg_id = 0, m1_id = 0, m2_id = 0;
    portico_ui_input tab_in = ZERO_IN;
    tab_in.key_count = 1;
    tab_in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_TAB, .pressed = true};

    for (int f = 0; f < 3; ++f) {
        const portico_ui_input *in = f == 0 ? &ZERO_IN : &tab_in;
        portico_ui_begin(ui, in);
        bg_id =
            portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "bg"}, .label = "BG"}).id;
        if (portico_ui_place_begin(ui,
                                   &(portico_ui_place_opts){.band = PORTICO_UI_BAND_MODAL,
                                                            .mode = PORTICO_UI_PLACE_CENTERED,
                                                            .layout = {.box = {.id = "dlg"}}})) {
            m1_id =
                portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "m1"}, .label = "M1"})
                    .id;
            m2_id =
                portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "m2"}, .label = "M2"})
                    .id;
            portico_ui_place_end(ui);
        }
        portico_ui_test_end(ui);
        if (f == 1)
            OT_EXPECT(portico_ui_focused(ui, m1_id));
        if (f == 2)
            OT_EXPECT(portico_ui_focused(ui, m2_id));
    }
    /* One more Tab wraps back to m1, never escaping to bg. */
    portico_ui_begin(ui, &tab_in);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "bg"}, .label = "BG"});
    if (portico_ui_place_begin(ui, &(portico_ui_place_opts){.band = PORTICO_UI_BAND_MODAL,
                                                            .mode = PORTICO_UI_PLACE_CENTERED,
                                                            .layout = {.box = {.id = "dlg"}}})) {
        (void)portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "m1"}, .label = "M1"});
        (void)portico_ui_button(ui, &(portico_ui_button_opts){.box = {.id = "m2"}, .label = "M2"});
        portico_ui_place_end(ui);
    }
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_focused(ui, m1_id));
    OT_EXPECT(!portico_ui_focused(ui, bg_id));

    portico_ui_release(ui);
}

int main(void) {
    test_open_close_persist();
    test_begin_gated_by_open_state();
    test_open_place_reports_hover_for_its_whole_surface();
    test_anchor_placement_and_flip();
    test_higher_band_blocks_base();
    test_click_outside_dismisses();
    test_escape_dismisses_top();
    test_centered_on_display();
    test_placed_node_parents_into_tree();
    test_placed_per_corner_radii_renders_and_damages();
    test_anchor_align_center_preserves_trigger_hit_box();
    test_unclamped_exact_allows_off_canvas_translation();
    test_tooltip_place_mode_flip_align_and_clamp();
    test_backdrop_place_mode_fills_area();
    test_cross_parent_duplicate_id_is_rejected();
    test_modal_band_traps_tab_focus();
    return OT_REPORT();
}
