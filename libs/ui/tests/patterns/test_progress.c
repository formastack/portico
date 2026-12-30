#include "../../src/render/drawlist.h"
#include "../../src/store/node.h"
#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui/patterns.h>
#include <string.h>

static const portico_ui_input IN0 = {.display_size = {400, 300}, .dt_seconds = 0.016f};

typedef struct a11y_scan {
    const portico_ui_semantics *progress;
} a11y_scan;

static void visit(const portico_ui_semantics *s, optics_gfx_rect bounds, portico_ui_id id,
                  portico_ui_id parent, void *user) {
    (void)bounds;
    (void)id;
    (void)parent;
    a11y_scan *scan = user;
    if (s->role == PORTICO_UI_ROLE_PROGRESS && !scan->progress)
        scan->progress = s;
}

static portico_ui_node *progress_node(portico_ui *ui) {
    return portico_ui_find(ui, portico_ui_current_id(ui, "p"));
}

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(ui != nullptr);

    portico_ui_begin(ui, &IN0);
    (void)portico_ui_progress(ui, &(portico_ui_progress_opts){
                                      .box = {.id = "p", .width = 200.0f},
                                      .value = 0.25f,
                                  });
    portico_ui_test_end(ui);

    portico_ui_node *n = progress_node(ui);
    OT_REQUIRE(n != nullptr);

    /* Two rects, one per node: the track on the container and the fill on its
     * child row. The fill is a quarter of the width. */
    float fills[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
    int rects = 0;
    const portico_ui_node *fill = portico_ui_node_first_child(n);
    for (const portico_ui_node *node = n; node;) {
        for (uint32_t i = 0; i < node->cmd_count && rects < 4; i++)
            if (node->cmds[i].kind == PORTICO_UI_DRAW_RECT)
                fills[rects++] = node->cmds[i].rel.w;
        node = (node == n) ? fill : nullptr;
    }
    OT_EXPECT(rects >= 2);
    bool saw_fill = false;
    for (int i = 0; i < rects; i++)
        saw_fill |= fills[i] > 49.0f && fills[i] < 51.0f;
    OT_EXPECT(saw_fill);

    /* Role is PROGRESS with the percentage as its value, not a slider. */
    a11y_scan scan = {};
    portico_ui_accessibility_walk(ui, visit, &scan);
    OT_REQUIRE(scan.progress != nullptr);
    OT_EXPECT(strcmp(scan.progress->name, "Progress") == 0);
    OT_EXPECT(strcmp(scan.progress->value, "25%") == 0);

    /* Clamping: over one fills the track; under zero stays empty; a custom
     * label/value_text is announced instead of the percentage. */
    portico_ui_begin(ui, &IN0);
    (void)portico_ui_progress(ui, &(portico_ui_progress_opts){
                                      .box = {.id = "p", .width = 200.0f},
                                      .value = 2.0f,
                                      .label = "Upload",
                                      .value_text = "done",
                                  });
    portico_ui_test_end(ui);
    scan = (a11y_scan){};
    portico_ui_accessibility_walk(ui, visit, &scan);
    OT_REQUIRE(scan.progress != nullptr);
    OT_EXPECT(strcmp(scan.progress->name, "Upload") == 0);
    OT_EXPECT(strcmp(scan.progress->value, "done") == 0);
    n = progress_node(ui);
    float max_fill = 0.0f;
    fill = portico_ui_node_first_child(n);
    for (const portico_ui_node *node = n; node;) {
        for (uint32_t i = 0; i < node->cmd_count; i++)
            if (node->cmds[i].kind == PORTICO_UI_DRAW_RECT)
                max_fill = fmaxf(max_fill, node->cmds[i].rel.w);
        node = (node == n) ? fill : nullptr;
    }
    OT_EXPECT(max_fill > 199.0f && max_fill < 201.0f);

    portico_ui_begin(ui, &IN0);
    (void)portico_ui_progress(ui, &(portico_ui_progress_opts){
                                      .box = {.id = "p", .width = 200.0f},
                                      .value = -3.0f,
                                  });
    portico_ui_test_end(ui);
    n = progress_node(ui);
    int zero_rects = 0;
    float zero_w = 0.0f;
    for (uint32_t i = 0; n && i < n->cmd_count; i++) {
        if (n->cmds[i].kind != PORTICO_UI_DRAW_RECT)
            continue;
        zero_rects++;
        zero_w = fmaxf(zero_w, n->cmds[i].rel.w);
    }
    /* Zero value emits the track only: no degenerate fill command. */
    OT_EXPECT(zero_rects == 1);
    OT_EXPECT(zero_w > 199.0f && zero_w < 201.0f);

    /* Indeterminate: the segment advances with dt, the frame is marked
     * animating, and the announced value is not a percentage. */
    {
        portico_ui_begin(ui, &IN0);
        (void)portico_ui_progress(ui, &(portico_ui_progress_opts){
                                          .box = {.id = "busy", .width = 200.0f},
                                          .indeterminate = true,
                                      });
        portico_ui_test_end(ui);
        OT_EXPECT(portico_ui_anim_pending(ui));
        scan = (a11y_scan){};
        portico_ui_accessibility_walk(ui, visit, &scan);
        OT_REQUIRE(scan.progress != nullptr);
        OT_EXPECT(strcmp(scan.progress->value, "in progress") == 0);

        portico_ui_node *busy = portico_ui_find(ui, portico_ui_current_id(ui, "busy"));
        OT_REQUIRE(busy != nullptr);
        float x0 = -1.0f;
        for (uint32_t i = 0; i < busy->cmd_count; i++)
            if (busy->cmds[i].kind == PORTICO_UI_DRAW_RECT && busy->cmds[i].rel.w < 199.0f)
                x0 = busy->cmds[i].rel.x;
        OT_EXPECT(x0 >= 0.0f);

        portico_ui_input in = IN0;
        in.dt_seconds = 0.5f;
        portico_ui_begin(ui, &in);
        (void)portico_ui_progress(ui, &(portico_ui_progress_opts){
                                          .box = {.id = "busy", .width = 200.0f},
                                          .indeterminate = true,
                                      });
        portico_ui_test_end(ui);
        busy = portico_ui_find(ui, portico_ui_current_id(ui, "busy"));
        float x1 = -1.0f;
        for (uint32_t i = 0; busy && i < busy->cmd_count; i++)
            if (busy->cmds[i].kind == PORTICO_UI_DRAW_RECT && busy->cmds[i].rel.w < 199.0f)
                x1 = busy->cmds[i].rel.x;
        OT_EXPECT(x1 > x0);
    }

    /* Stretched column: default width stretches to fill the container. */
    {
        portico_ui_id sid = 0;
        for (int f = 0; f < 2; f++) {
            portico_ui_begin(ui, &IN0);
            portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.width = 360.0f},
                                                                  .cross = PORTICO_UI_STRETCH});
            sid = portico_ui_progress(ui,
                                      &(portico_ui_progress_opts){
                                          .box = {.id = "stretched"},
                                          .value = 0.5f,
                                      })
                      .id;
            portico_ui_close(ui);
            portico_ui_test_end(ui);
        }
        const portico_ui_node *sn = portico_ui_find(ui, sid);
        OT_REQUIRE(sn != nullptr);
        OT_EXPECT_NEAR(sn->final_rect.w, 360.0f, 0.01f);
        float rect_ws[4] = {};
        int rect_n = 0;
        for (uint32_t i = 0; i < sn->cmd_count && rect_n < 4; i++) {
            if (sn->cmds[i].kind == PORTICO_UI_DRAW_RECT)
                rect_ws[rect_n++] = sn->cmds[i].rel.w;
        }
        OT_REQUIRE(rect_n == 2);
        OT_EXPECT_NEAR(rect_ws[0], 360.0f, 0.01f);
        OT_EXPECT_NEAR(rect_ws[1], 180.0f, 0.01f);
    }

    /* Null context is inert. */
    (void)portico_ui_progress(nullptr, nullptr);

    portico_ui_release(ui);
    return OT_REPORT();
}
