/* test_devtools.c — runtime in-process DevTools and introspection ABI (ADR-0195).
 *
 * Covers:
 * - Zero hardcoded keybindings in libportico_ui (F12 and Ctrl+Shift+I do NOT
 *   toggle DevTools when driven directly through portico_ui_devtools).
 * - Panel layout in PORTICO_UI_BAND_NOTIFY, element picking via portico_ui_node_at,
 *   picker exclusion of DevTools' own subtree, single-node style probe,
 *   keyboard tree navigation, and all 4 panels building within the arena.
 * - Zero-damage visual overlays (portico_ui_devtools_paint_overlay and snapshot
 *   display-list encoding add 0 UI nodes and perturb 0 UI damage rects).
 * - Extended portico_ui_stats (focused_id, active_id, text_glyphs, damage_rects).
 * - Clean compile-out behavior when PORTICO_DEVTOOLS_ENABLED == 0.
 */

#include "optics_test.h"
#include "ui_test.h"
#include <optics/gfx/canvas_cpu.h>
#include <portico/ui/devtools.h>

static const portico_ui_input IN0 = {
    .cursor = {-100, -100}, .display_size = {800, 400}, .dt_seconds = 0.016f};

typedef struct host {
    portico_ui_devtools_state dt;
    portico_ui_id target;
    bool target_touched; /* the target button saw a press or a click this frame */
    portico_ui_id styled;
    optics_gfx_rect damage[PORTICO_UI_DAMAGE_RECTS_CAPACITY];
    uint32_t damage_count;
} host;

static bool frame(portico_ui *ui, host *h, const portico_ui_input *in) {
    portico_ui_begin(ui, in);
    const portico_ui_response tr =
        portico_ui_button(ui, &(portico_ui_button_opts){
                                  .box = {.id = "target", .width = 100.0f, .height = 30.0f},
                                  .label = "target",
                              });
    h->target = tr.id;
    h->target_touched = tr.pressed || tr.clicked;
    portico_ui_push_style(ui, (portico_ui_style){.fields = PORTICO_UI_STYLE_BG, .bg = 0xff112233u});
    h->styled = portico_ui_label(ui,
                                 &(portico_ui_label_opts){
                                     .box = {.id = "styled"},
                                     .text = "Styled",
                                     .size = 18.0f,
                                 })
                    .id;
    portico_ui_pop_style(ui);

    const portico_ui_devtools_metrics metrics = {
        .cpu_frame_ms = 1.25f,
        .damage = h->damage,
        .damage_count = h->damage_count,
    };
    const bool visible = portico_ui_devtools(ui, &(portico_ui_devtools_opts){
                                                     .state = &h->dt,
                                                     .metrics = &metrics,
                                                 });
    portico_ui_test_end(ui);
    const uint32_t n = portico_ui_damage_rects(
        ui, &(portico_ui_damage_opts){.rects = h->damage,
                                      .capacity = PORTICO_UI_DAMAGE_RECTS_CAPACITY});
    h->damage_count = n < PORTICO_UI_DAMAGE_RECTS_CAPACITY ? n : PORTICO_UI_DAMAGE_RECTS_CAPACITY;
    return visible;
}

#if PORTICO_DEVTOOLS_ENABLED
/* First Elements-tree row (pre-order) inside the DevTools subtree. */
static const portico_ui_node *first_tree_row(const portico_ui_node *n) {
    portico_ui_semantics sem = {};
    if (portico_ui_node_semantics(n, &sem) && sem.role == PORTICO_UI_ROLE_TREEITEM)
        return n;
    for (const portico_ui_node *c = portico_ui_node_first_child(n); c;
         c = portico_ui_node_next_sibling(c)) {
        const portico_ui_node *r = first_tree_row(c);
        if (r)
            return r;
    }
    return nullptr;
}
#endif

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(ui != nullptr);

    host h = {};

    /* Frame 1: closed. */
    OT_EXPECT(!frame(ui, &h, &IN0));
    OT_EXPECT(!h.dt.open);

    portico_ui_stats st = {};
    OT_EXPECT(!portico_ui_get_stats(nullptr, &st));
    OT_EXPECT(!portico_ui_get_stats(ui, nullptr));
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    OT_EXPECT(st.live_nodes > 0);
    const uint32_t nodes_closed = st.live_nodes;
    const portico_ui_id target = h.target;
    OT_EXPECT(target != 0);

    /* Introspection ABI works in every build (even when DevTools compiled out). */
    portico_ui_node *hit = portico_ui_node_at(ui, (optics_gfx_point){50, 15});
    OT_EXPECT(hit && portico_ui_node_id(hit) == target);

    /* Extended stats: focus reporting. */
    portico_ui_set_focus(ui, target);
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    OT_EXPECT(st.focused_id == target);
    portico_ui_set_focus(ui, 0);

    /* ADR-0195: libportico_ui must NEVER toggle on F12 or Ctrl+Shift+I itself. */
    {
        portico_ui_input in = IN0;
        in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_F12, .pressed = true};
        in.key_count = 1;
        OT_EXPECT(!frame(ui, &h, &in));
        OT_EXPECT(!h.dt.open);

        in = IN0;
        in.mods = PORTICO_UI_MOD_CTRL | PORTICO_UI_MOD_SHIFT;
        in.keys[0] = (portico_ui_key_event){.key = 'i', .pressed = true};
        in.key_count = 1;
        OT_EXPECT(!frame(ui, &h, &in));
        OT_EXPECT(!h.dt.open);
    }

#if PORTICO_DEVTOOLS_ENABLED
    /* Host opens DevTools explicitly via state.open. */
    h.dt.open = true;
    OT_EXPECT(frame(ui, &h, &IN0));
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    OT_EXPECT(st.live_nodes > nodes_closed);

    /* Target at x=0..100 is outside the right-docked drawer; drawer is in BAND_NOTIFY. */
    portico_ui_node *target_node = portico_ui_find(ui, target);
    OT_REQUIRE(target_node != nullptr);
    OT_EXPECT(portico_ui_node_band(target_node) == PORTICO_UI_BAND_BASE);
    hit = portico_ui_node_at(ui, (optics_gfx_point){50, 15});
    OT_EXPECT(hit && portico_ui_node_id(hit) == target);

    /* Panel root sits in BAND_NOTIFY, and a point inside the drawer hits a
     * descendant of DevTools' own subtree. */
    portico_ui_node *dt_root = portico_ui_find(ui, h.dt.root_id);
    OT_REQUIRE(dt_root != nullptr);
    OT_EXPECT(portico_ui_node_band(dt_root) == PORTICO_UI_BAND_NOTIFY);
    hit = portico_ui_node_at(ui, (optics_gfx_point){790, 20});
    OT_EXPECT(hit != nullptr);
    bool in_devtools = false;
    for (portico_ui_node *n = hit; n; n = portico_ui_node_parent(n)) {
        if (portico_ui_node_id(n) == h.dt.root_id) {
            in_devtools = true;
            break;
        }
    }
    OT_EXPECT(in_devtools);

    /* Element picker: armed from the frame after `picking` is set, it selects
     * the application target, disarms, switches to Elements, and re-expands any
     * collapsed ancestor. The press never reaches the picked widget, so it
     * neither presses nor activates. */
    {
        portico_ui_node *target_parent = portico_ui_node_parent(portico_ui_find(ui, target));
        OT_EXPECT(target_parent != nullptr);
        h.dt.collapsed[0] = portico_ui_node_id(target_parent);
        h.dt.collapsed_count = 1;
        h.dt.panel = PORTICO_UI_DEVTOOLS_FRAME;
        h.dt.picking = true;
        OT_EXPECT(frame(ui, &h, &IN0)); /* arms the picker */

        portico_ui_input in = IN0;
        in.cursor = (optics_gfx_point){50, 15};
        in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
        in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(!h.dt.picking);
        OT_EXPECT(h.dt.selected == target);
        OT_EXPECT(h.dt.panel == PORTICO_UI_DEVTOOLS_ELEMENTS);
        OT_EXPECT(!h.target_touched);

        in.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
        in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
        in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(!h.target_touched); /* the release does not click it either */
        OT_EXPECT(h.dt.collapsed_count == 0);
    }

    /* Esc cancels an armed picker. */
    {
        h.dt.picking = true;
        OT_EXPECT(frame(ui, &h, &IN0));
        portico_ui_input in = IN0;
        in.key_count = 1;
        in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_ESCAPE, .pressed = true};
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(!h.dt.picking);
    }

    /* Picker ignores clicks inside DevTools' own subtree. */
    h.dt.picking = true;
    OT_EXPECT(frame(ui, &h, &IN0));
    {
        portico_ui_input in = IN0;
        in.cursor = (optics_gfx_point){790, 20};
        in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(h.dt.selected == target);
        h.dt.picking = false;
    }

    /* Single-node style probe captures selected node on the next build. */
    h.dt.selected = h.styled;
    OT_EXPECT(frame(ui, &h, &IN0));
    OT_EXPECT(frame(ui, &h, &IN0));
    portico_ui_node *styled = portico_ui_find(ui, h.styled);
    OT_REQUIRE(styled != nullptr);
    portico_ui_node_style_info si = {};
    OT_EXPECT(portico_ui_node_style(styled, &si));
    OT_EXPECT(si.id == h.styled);
    OT_EXPECT(si.text_size == 18.0f);
    OT_EXPECT(si.style.bg == 0xff112233u);
    OT_EXPECT((si.style_fields & PORTICO_UI_STYLE_BG) != 0);

    /* Keyboard tree navigation on Elements panel. Picking `styled` (the last
     * leaf) focuses the tree, so UP steps to its predecessor and DOWN returns. */
    {
        h.dt.picking = true;
        OT_EXPECT(frame(ui, &h, &IN0));
        portico_ui_input in = IN0;
        in.cursor = (optics_gfx_point){20, 42};
        in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(h.dt.selected == h.styled);
        const portico_ui_id before = h.dt.selected;

        in = IN0;
        in.key_count = 1;
        in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_UP, .pressed = true};
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(h.dt.selected != before);

        in = IN0;
        in.key_count = 1;
        in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_DOWN, .pressed = true};
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(h.dt.selected == before);

        /* Focus elsewhere (the app's button): arrows are no longer the tree's. */
        portico_ui_set_focus(ui, h.target);
        in = IN0;
        in.key_count = 1;
        in.keys[0] = (portico_ui_key_event){.key = PORTICO_UI_KEY_UP, .pressed = true};
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(h.dt.selected == before);
    }

    /* Collapsed-set hygiene: ids of nodes that no longer exist are dropped. */
    {
        h.dt.collapsed[0] = 0xdeadbeefull;
        h.dt.collapsed_count = 1;
        OT_EXPECT(frame(ui, &h, &IN0));
        OT_EXPECT(h.dt.collapsed_count == 0);
    }

    /* Collapsing an ancestor of the selection (its chevron, not the row) moves
     * the selection to that ancestor instead of hiding the selected row. */
    {
        h.dt.selected = h.styled;
        OT_EXPECT(frame(ui, &h, &IN0));
        OT_EXPECT(frame(ui, &h, &IN0));
        const portico_ui_node *row = first_tree_row(portico_ui_find(ui, h.dt.root_id));
        OT_REQUIRE(row != nullptr);
        const optics_gfx_rect rr = portico_ui_node_bounds(row);
        portico_ui_input in = IN0;
        in.cursor = (optics_gfx_point){rr.x + 4.0f + 7.0f, rr.y + rr.h * 0.5f}; /* chevron */
        in.mouse_down[PORTICO_UI_MOUSE_LEFT] = in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
        OT_EXPECT(frame(ui, &h, &in));
        in.mouse_down[PORTICO_UI_MOUSE_LEFT] = in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
        in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
        OT_EXPECT(frame(ui, &h, &in));
        OT_EXPECT(h.dt.collapsed_count == 1);
        OT_EXPECT(h.dt.selected == portico_ui_node_id(portico_ui_root(ui)));
        h.dt.collapsed_count = 0;
        h.dt.selected = h.styled;
    }

    /* All 4 orthogonal panels build cleanly without arena overflow. */
    for (uint32_t p = 0; p < PORTICO_UI_DEVTOOLS_PANEL_COUNT; ++p) {
        h.dt.panel = (portico_ui_devtools_panel)p;
        OT_EXPECT(frame(ui, &h, &IN0));
        OT_EXPECT(portico_ui_test_overflow(ui) == 0);
        OT_EXPECT(portico_ui_root(ui) != nullptr);
    }

    /* Zero-damage visual overlays: settle the Elements panel, then enable all
     * overlays and verify 0 added UI nodes and 0 UI damage perturbation. */
    h.dt.panel = PORTICO_UI_DEVTOOLS_ELEMENTS;
    h.dt.selected = target;
    h.dt.overlays = PORTICO_UI_DEVTOOLS_OVERLAY_NONE;
    for (int i = 0; i < 30; ++i)
        OT_EXPECT(frame(ui, &h, &IN0));
    OT_EXPECT(!portico_ui_frame_needs_repaint(ui));
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    const uint32_t nodes_without_overlay = st.live_nodes;

    h.dt.overlays = PORTICO_UI_DEVTOOLS_OVERLAY_SELECTION |
                    PORTICO_UI_DEVTOOLS_OVERLAY_LAYOUT_BOUNDS | PORTICO_UI_DEVTOOLS_OVERLAY_DAMAGE;
    OT_EXPECT(frame(ui, &h, &IN0));
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    OT_EXPECT(st.live_nodes == nodes_without_overlay);
    OT_EXPECT(!portico_ui_frame_needs_repaint(ui));

    /* Direct canvas overlay painting via portico_ui_devtools_paint_overlay:
     * verify real pixels are drawn on a CPU canvas. */
    {
        optics_gfx_canvas *canvas = nullptr;
        optics_gfx_canvas_desc cd = OPTICS_GFX_INIT(
            canvas_desc, .backend = OPTICS_GFX_CANVAS_BACKEND_CPU, .width = 800, .height = 400);
        OT_REQUIRE(optics_gfx_canvas_create(&cd, &canvas) == OPTICS_GFX_OK);
        optics_gfx_color clear = optics_gfx_color_rgba(0, 0, 0, 255);
        OT_REQUIRE(optics_gfx_canvas_begin(canvas, &(optics_gfx_canvas_pass_desc){
                                                       .type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                       .clear_color = &clear}) == OPTICS_GFX_OK);
        portico_ui_devtools_paint_overlay(ui, &h.dt, canvas);
        OT_EXPECT(optics_gfx_canvas_end(canvas) == OPTICS_GFX_OK);
        uint32_t rw = 0, rh = 0, stride = 0;
        const uint8_t *px = optics_gfx_canvas_read_pixels(canvas, &rw, &rh, &stride);
        OT_REQUIRE(px != nullptr);
        size_t lit = 0;
        for (uint32_t y = 0; y < rh; ++y) {
            for (uint32_t x = 0; x < rw; ++x) {
                const uint8_t *p = px + (size_t)y * stride + (size_t)x * 4u;
                if (p[0] || p[1] || p[2])
                    lit++;
            }
        }
        OT_EXPECT(lit > 100);
        optics_gfx_canvas_release(canvas);
    }

    /* Snapshot display-list overlay encoding (ADR-0124/0195): submitting the
     * immutable snapshot with Selection overlay active changes pixels in the
     * target region compared to overlays=NONE without perturbing UI damage. */
    {
        optics_gfx_canvas *c_off = nullptr;
        optics_gfx_canvas *c_on = nullptr;
        optics_gfx_canvas_desc cd = OPTICS_GFX_INIT(
            canvas_desc, .backend = OPTICS_GFX_CANVAS_BACKEND_CPU, .width = 800, .height = 400);
        OT_REQUIRE(optics_gfx_canvas_create(&cd, &c_off) == OPTICS_GFX_OK);
        OT_REQUIRE(optics_gfx_canvas_create(&cd, &c_on) == OPTICS_GFX_OK);
        optics_gfx_color clear = optics_gfx_color_rgba(0, 0, 0, 255);

        h.dt.overlays = PORTICO_UI_DEVTOOLS_OVERLAY_NONE;
        OT_EXPECT(frame(ui, &h, &IN0));
        OT_REQUIRE(optics_gfx_canvas_begin(c_off, &(optics_gfx_canvas_pass_desc){
                                                      .type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                      .clear_color = &clear}) == OPTICS_GFX_OK);
        OT_EXPECT(portico_ui_test_snapshot_render(ui, c_off) == OPTICS_GFX_OK);
        OT_REQUIRE(optics_gfx_canvas_end(c_off) == OPTICS_GFX_OK);

        h.dt.overlays = PORTICO_UI_DEVTOOLS_OVERLAY_SELECTION;
        OT_EXPECT(frame(ui, &h, &IN0));
        OT_REQUIRE(optics_gfx_canvas_begin(c_on, &(optics_gfx_canvas_pass_desc){
                                                     .type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                                                     .clear_color = &clear}) == OPTICS_GFX_OK);
        OT_EXPECT(portico_ui_test_snapshot_render(ui, c_on) == OPTICS_GFX_OK);
        OT_REQUIRE(optics_gfx_canvas_end(c_on) == OPTICS_GFX_OK);

        uint32_t rw = 0, rh = 0, stride = 0;
        const uint8_t *p_off = optics_gfx_canvas_read_pixels(c_off, &rw, &rh, &stride);
        const uint8_t *p_on = optics_gfx_canvas_read_pixels(c_on, &rw, &rh, &stride);
        OT_REQUIRE(p_off != nullptr && p_on != nullptr);
        size_t diff_pixels = 0;
        for (uint32_t y = 0; y < 32; ++y) {
            for (uint32_t x = 0; x < 104; ++x) {
                const uint8_t *a = p_off + (size_t)y * stride + (size_t)x * 4u;
                const uint8_t *b = p_on + (size_t)y * stride + (size_t)x * 4u;
                if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2])
                    diff_pixels++;
            }
        }
        OT_EXPECT(diff_pixels > 100);
        optics_gfx_canvas_release(c_off);
        optics_gfx_canvas_release(c_on);
        h.dt.overlays = PORTICO_UI_DEVTOOLS_OVERLAY_NONE;
    }

    /* Live-region announcements and optional host measurements. */
    {
        portico_ui_devtools_record_announcement(&h.dt, "Saved successfully",
                                                PORTICO_UI_ANNOUNCEMENT_POLITE);
        portico_ui_devtools_record_announcement(&h.dt, "Connection lost",
                                                PORTICO_UI_ANNOUNCEMENT_ASSERTIVE);
        OT_EXPECT(h.dt.announce_count == 2);
        h.dt.panel = PORTICO_UI_DEVTOOLS_INPUT_A11Y;
        OT_EXPECT(frame(ui, &h, &IN0));
        OT_EXPECT(portico_ui_test_overflow(ui) == 0);

        /* A frame without host measurements must leave the history alone. */
        const uint32_t head = h.dt.cpu_history_head;
        const uint32_t last =
            (head + PORTICO_UI_DEVTOOLS_HISTORY_LEN - 1) % PORTICO_UI_DEVTOOLS_HISTORY_LEN;
        OT_EXPECT(h.dt.cpu_history_count > 0 && h.dt.cpu_history[last] == 1.25f);
        portico_ui_begin(ui, &IN0);
        h.dt.panel = PORTICO_UI_DEVTOOLS_FRAME;
        OT_EXPECT(portico_ui_devtools(ui, &(portico_ui_devtools_opts){.state = &h.dt}));
        OT_EXPECT(h.dt.cpu_history_head == head);
        portico_ui_test_end(ui);
        OT_EXPECT(portico_ui_test_overflow(ui) == 0);
    }

    /* Docking modes: RIGHT and BOTTOM shrink root viewport (zero occlusion);
     * OVERLAY preserves full application dimensions; edge drag resizes live. */
    {
        h.dt.panel = PORTICO_UI_DEVTOOLS_ELEMENTS;
        h.dt.dock = PORTICO_UI_DEVTOOLS_DOCK_RIGHT;
        h.dt.dock_size = 0.0f;
        OT_EXPECT(frame(ui, &h, &IN0));
        optics_gfx_rect rr = portico_ui_node_bounds(portico_ui_root(ui));
        OT_EXPECT(rr.w < 800.0f && rr.w > 0.0f);
        OT_EXPECT(rr.h == 400.0f);

        /* Drag the left edge of the right-docked panel 40px further left. */
        const float edge_x = rr.w;
        portico_ui_input drag = IN0;
        drag.cursor = (optics_gfx_point){edge_x, 200.0f};
        drag.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
        drag.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
        OT_EXPECT(frame(ui, &h, &drag));
        OT_EXPECT(portico_ui_get_cursor_hint(ui) == PORTICO_UI_CURSOR_RESIZE_EW);
        OT_EXPECT(h.dt.resizing);

        drag.cursor = (optics_gfx_point){edge_x - 40.0f, 200.0f};
        drag.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = false;
        OT_EXPECT(frame(ui, &h, &drag));
        const optics_gfx_rect rr_wider = portico_ui_node_bounds(portico_ui_root(ui));
        OT_EXPECT(rr_wider.w < rr.w);

        drag.mouse_down[PORTICO_UI_MOUSE_LEFT] = false;
        OT_EXPECT(frame(ui, &h, &drag));
        OT_EXPECT(!h.dt.resizing);

        h.dt.dock = PORTICO_UI_DEVTOOLS_DOCK_BOTTOM;
        h.dt.dock_size = 0.0f;
        OT_EXPECT(frame(ui, &h, &IN0));
        const optics_gfx_rect rb = portico_ui_node_bounds(portico_ui_root(ui));
        OT_EXPECT(rb.w == 800.0f);
        OT_EXPECT(rb.h < 400.0f && rb.h > 0.0f);

        h.dt.dock = PORTICO_UI_DEVTOOLS_DOCK_OVERLAY;
        h.dt.dock_size = 0.0f;
        OT_EXPECT(frame(ui, &h, &IN0));
        const optics_gfx_rect ro = portico_ui_node_bounds(portico_ui_root(ui));
        OT_EXPECT(ro.w == 800.0f);
        OT_EXPECT(ro.h == 400.0f);
        h.dt.dock = PORTICO_UI_DEVTOOLS_DOCK_RIGHT;
    }

    /* Closing DevTools returns live_nodes to baseline after grace frames. */
    h.dt.open = false;
    OT_EXPECT(!frame(ui, &h, &IN0));
    for (int i = 0; i < 10; ++i)
        OT_EXPECT(!frame(ui, &h, &IN0));
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    OT_EXPECT(st.live_nodes <= nodes_closed + 2);
#else
    /* Compile-out verification: even when state.open = true, devtools is a no-op. */
    h.dt.open = true;
    OT_EXPECT(!frame(ui, &h, &IN0));
    OT_EXPECT(portico_ui_get_stats(ui, &st));
    OT_EXPECT(st.live_nodes == nodes_closed);
    h.dt.open = false;
#endif

    /* Mid-build stats report the last completed frame's damage count. */
    {
        portico_ui_theme hoverable = portico_ui_theme_default();
        hoverable.color_hover = optics_gfx_color_rgba(0xe2, 0xe5, 0xec, 0xff);
        portico_ui_set_theme(ui, hoverable);
        portico_ui_input moved = IN0;
        moved.cursor = (optics_gfx_point){50, 15};
        (void)frame(ui, &h, &moved);
        const uint32_t after_end = portico_ui_damage_rects(ui, nullptr);
        OT_EXPECT(after_end > 0);
        OT_EXPECT(portico_ui_get_stats(ui, &st));
        OT_EXPECT(st.damage_rects == after_end);

        portico_ui_begin(ui, &IN0);
        OT_EXPECT(portico_ui_get_stats(ui, &st));
        OT_EXPECT(st.damage_rects == after_end);
        portico_ui_test_end(ui);
    }

    portico_ui_release(ui);
    return OT_REPORT();
}
