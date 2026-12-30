/* Check steady frames, localized damage and growth without timing thresholds. */
#include "optics_test.h"

#include <portico/ui.h>

#include <stdio.h>

static void build_grid_ui(portico_ui *ui, const portico_ui_input *in, uint32_t count,
                          uint32_t mutated_index, uint32_t generation) {
    portico_ui_begin(ui, in);
    portico_ui_column_begin(ui, &(portico_ui_layout_opts){.gap = 2.0f});
    for (uint32_t i = 0; i < count; i++) {
        char id_buf[32];
        char label_buf[64];
        snprintf(id_buf, sizeof id_buf, "row_%u", i);
        if (i == mutated_index)
            snprintf(label_buf, sizeof label_buf, "Row %u (rev %u)", i, generation);
        else
            snprintf(label_buf, sizeof label_buf, "Row %u", i);
        portico_ui_label(ui, &(portico_ui_label_opts){.box = {.id = id_buf}, .text = label_buf});
    }
    portico_ui_column_end(ui);
    portico_ui_end(ui);
}

int main(void) {
    portico_ui *ui = nullptr;
    OT_REQUIRE(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    OT_REQUIRE(ui != nullptr);

    portico_ui_input in = {};
    in.display_size = (optics_gfx_point){800.0f, 1200.0f};
    in.dt_seconds = 1.0f / 60.0f;

    /* Frame 1: cold build of 64 rows */
    build_grid_ui(ui, &in, 64, UINT32_MAX, 0);
    portico_ui_scene_snapshot *snap1 = nullptr;
    OT_REQUIRE(portico_ui_snapshot_create(ui, &snap1) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(ui, snap1) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(snap1);

    /* Frame 2: identical steady-state frame must report zero damage rects */
    build_grid_ui(ui, &in, 64, UINT32_MAX, 0);
    portico_ui_stats stats_steady = {};
    OT_EXPECT(portico_ui_get_stats(ui, &stats_steady));
    OT_EXPECT(stats_steady.overflow == 0);
    OT_EXPECT(stats_steady.duplicate_count == 0);
    OT_EXPECT(stats_steady.arena_used > 0 && stats_steady.arena_used < stats_steady.arena_capacity);

    optics_gfx_rect rects[PORTICO_UI_DAMAGE_RECTS_CAPACITY] = {};
    const uint32_t steady_dmg = portico_ui_damage_rects(
        ui,
        &(portico_ui_damage_opts){.rects = rects, .capacity = PORTICO_UI_DAMAGE_RECTS_CAPACITY});
    OT_EXPECT(steady_dmg == 0);

    portico_ui_scene_snapshot *snap2 = nullptr;
    OT_REQUIRE(portico_ui_snapshot_create(ui, &snap2) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_activate(ui, snap2) == OPTICS_GFX_OK);
    portico_ui_snapshot_release(snap2);

    /* Frame 3: mutate 1 leaf out of 64 -> localized partial damage < 10% of viewport */
    build_grid_ui(ui, &in, 64, 17, 1);
    const uint32_t mut_dmg = portico_ui_damage_rects(
        ui,
        &(portico_ui_damage_opts){.rects = rects, .capacity = PORTICO_UI_DAMAGE_RECTS_CAPACITY});
    OT_EXPECT(mut_dmg > 0);
    double dmg_area = 0.0;
    for (uint32_t i = 0; i < mut_dmg; i++)
        dmg_area += (double)rects[i].w * (double)rects[i].h;
    const double viewport_area = (double)in.display_size.x * (double)in.display_size.y;
    OT_EXPECT(dmg_area / viewport_area < 0.10);

    /* Frame 4: scale up to 500 retained widgets without overflow or id collision */
    build_grid_ui(ui, &in, 500, UINT32_MAX, 0);
    portico_ui_stats stats_500 = {};
    OT_EXPECT(portico_ui_get_stats(ui, &stats_500));
    OT_EXPECT(stats_500.live_nodes >= 500);
    OT_EXPECT(stats_500.overflow == 0);
    OT_EXPECT(stats_500.duplicate_count == 0);

    portico_ui_scene_snapshot *snap500 = nullptr;
    OT_REQUIRE(portico_ui_snapshot_create(ui, &snap500) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_snapshot_display_list(snap500) != nullptr);
    portico_ui_snapshot_release(snap500);

    portico_ui_release(ui);
    return OT_REPORT();
}
