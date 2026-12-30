/* test_stress.c — boundary conditions and load: many nodes, deep nesting,
 * arena pressure, store growth. Deterministic boundary tests (no timing,
 * no randomised soak — that shape lives in test_store_spike.c). */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

static const portico_ui_input IN0 = {.display_size = {800, 600}, .dt_seconds = 0.016f};

/* ------------------------------------------------------------------ */
/*  Many nodes force store growth beyond the default 256 slots        */
/* ------------------------------------------------------------------ */
static void test_many_nodes(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* frame 1: create 500 labels */
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    for (int i = 0; i < 500; i++) {
        char lbl[32];
        snprintf(lbl, sizeof lbl, "item_%d", i);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = lbl});
    }
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    OT_EXPECT(root != nullptr);
    /* first child of root is the column; its first child is the first label */
    portico_ui_node *col = portico_ui_node_first_child(root);
    OT_EXPECT(col != nullptr);
    int count = 0;
    for (portico_ui_node *c = portico_ui_node_first_child(col); c;
         c = portico_ui_node_next_sibling(c))
        count++;
    OT_EXPECT(count == 500);

    /* frame 2: all 500 still present (stable identity) */
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    for (int i = 0; i < 500; i++) {
        char lbl[32];
        snprintf(lbl, sizeof lbl, "item_%d", i);
        portico_ui_label(ui, &(portico_ui_label_opts){.text = lbl});
    }
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    OT_EXPECT(portico_ui_test_overflow(ui) == 0);

    portico_ui_release(ui);
}

/* ------------------------------------------------------------------ */
/*  Deep nesting: the container stack caps at 64; beyond that, pushes */
/*  are silently ignored. We verify the tree stops growing.           */
/* ------------------------------------------------------------------ */
static void test_deep_nesting(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* 50-deep: should succeed */
    portico_ui_begin(ui, &IN0);
    for (int i = 0; i < 50; i++)
        portico_ui_column_begin(ui, nullptr);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "deep"});
    for (int i = 0; i < 50; i++)
        portico_ui_close(ui);
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *n = portico_ui_node_first_child(root);
    int depth = 0;
    while (n && portico_ui_node_first_child(n)) {
        depth++;
        n = portico_ui_node_first_child(n);
    }
    OT_EXPECT(depth == 50);

    /* 70-deep: pushes beyond 64 stack entries fail and set overflow. */
    portico_ui_begin(ui, &IN0);
    for (int i = 0; i < 70; i++)
        portico_ui_column_begin(ui, nullptr);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "too deep"});
    for (int i = 0; i < 70; i++)
        portico_ui_close(ui);
    portico_ui_test_end(ui);

    OT_EXPECT(portico_ui_test_overflow(ui) & PORTICO_UI_OVERFLOW_CONTAINER_STACK);

    root = portico_ui_root(ui);
    n = portico_ui_node_first_child(root);
    depth = 0;
    while (n && portico_ui_node_first_child(n)) {
        depth++;
        n = portico_ui_node_first_child(n);
    }
    /* root (1) + max 63 additional containers = depth 63 */
    OT_EXPECT(depth == 63);

    portico_ui_release(ui);
}

/* ------------------------------------------------------------------ */
/*  Arena pressure: many draw commands per frame                      */
/* ------------------------------------------------------------------ */
static void test_arena_pressure(void) {
    portico_ui *ui = nullptr;
    /* tiny arena to force pressure */
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){.arena_bytes = 4096}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    for (int i = 0; i < 200; i++) {
        /* each button pushes multiple draw commands and arena-copies text */
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "X"}).clicked) { /* ignore */
        }
    }
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    /* With a 4 KiB arena and 200 buttons, overflow is certain: each
     * button arena-copies its label plus at least one draw command, far
     * past 4 KiB. The contract is a REPORTED overflow (never a crash,
     * never silent truncation) — assert the flag, and that a follow-up
     * frame on a fresh arena resets it. */
    OT_EXPECT(portico_ui_test_overflow(ui) == PORTICO_UI_OVERFLOW_ARENA);

    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "one"});
    portico_ui_close(ui);
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_test_overflow(ui) == 0); /* flag is per frame */

    portico_ui_release(ui);
}

/* ------------------------------------------------------------------ */
/*  Rapid node churn: enter / leave / re-enter many ids               */
/* ------------------------------------------------------------------ */
static void test_rapid_churn(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    /* Frame 1: 100 buttons */
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    for (int i = 0; i < 100; i++) {
        char lbl[16];
        snprintf(lbl, sizeof lbl, "b%d", i);
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = lbl}).clicked) { /* ignore */
        }
    }
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    /* Frame 2: only even ids remain */
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    for (int i = 0; i < 100; i += 2) {
        char lbl[16];
        snprintf(lbl, sizeof lbl, "b%d", i);
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = lbl}).clicked) { /* ignore */
        }
    }
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    /* Frame 3: restore all 100 */
    portico_ui_begin(ui, &IN0);
    portico_ui_column_begin(ui, nullptr);
    for (int i = 0; i < 100; i++) {
        char lbl[16];
        snprintf(lbl, sizeof lbl, "b%d", i);
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = lbl}).clicked) { /* ignore */
        }
    }
    portico_ui_close(ui);
    portico_ui_test_end(ui);

    OT_EXPECT(portico_ui_test_overflow(ui) == 0);

    portico_ui_release(ui);
}

/* ------------------------------------------------------------------ */
/*  Id collision: same label in same scope reuses the same node       */
/* ------------------------------------------------------------------ */
static void test_id_collision_reuses_node(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_begin(ui, &IN0);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "Dup"});
    portico_ui_button(
        ui, &(portico_ui_button_opts){.label = "Dup"}); /* same id — should resolve to same node */
    portico_ui_test_end(ui);

    portico_ui_node *root = portico_ui_root(ui);
    portico_ui_node *first = portico_ui_node_first_child(root);
    portico_ui_node *second = portico_ui_node_next_sibling(first);
    /* Same label in the same scope derives the same portico_ui_id (ADR-0026),
     * so the second call re-touched the SAME node instead of creating a
     * sibling — the tree holds one child. NOTE: this pins the
     * reconciler's merge behaviour as contract; a caller wanting two
     * buttons must disambiguate the id (portico_ui_push_id). */
    OT_EXPECT(second == nullptr);
    OT_EXPECT(first != nullptr);

    portico_ui_release(ui);
}

int main(void) {
    test_many_nodes();
    test_deep_nesting();
    test_arena_pressure();
    test_rapid_churn();
    test_id_collision_reuses_node();
    return OT_REPORT();
}
