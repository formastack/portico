/* icon_registry.c — built-in geometric chrome glyphs and per-context vector icon registry.
 *
 * Built-in icons are limited strictly to the four directional chevrons needed
 * by built-in patterns (tree_view disclosure, datagrid sort). All application
 * icons are registered per `portico_ui` context via `portico_ui_icon_register`,
 * using generational slot handles so unregistered ids and cached coverage
 * masks can never alias.
 */

#include "icon_registry.h"
#include "../internal.h"
#include "icon_mask.h"

#include <string.h>

enum : uint32_t {
    PORTICO_UI_ICON_MAX_CMDS = 8192u,
    PORTICO_UI_ICON_MAX_REGISTERED = 4096u,
    PORTICO_UI_ICON_SLOT_MASK = 0xFFFFu,
    PORTICO_UI_ICON_GEN_SHIFT = 16u,
};

/* Minimal built-in geometric chrome glyphs (24x24 box, stroke mode). */
static const portico_ui_icon_cmd k_chevron_up_cmds[] = {
    {.kind = PORTICO_UI_ICON_CMD_MOVE, .params = {18.0f, 15.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {12.0f, 9.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {6.0f, 15.0f}},
};

static const portico_ui_icon_cmd k_chevron_down_cmds[] = {
    {.kind = PORTICO_UI_ICON_CMD_MOVE, .params = {6.0f, 9.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {12.0f, 15.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {18.0f, 9.0f}},
};

static const portico_ui_icon_cmd k_chevron_left_cmds[] = {
    {.kind = PORTICO_UI_ICON_CMD_MOVE, .params = {15.0f, 18.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {9.0f, 12.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {15.0f, 6.0f}},
};

static const portico_ui_icon_cmd k_chevron_right_cmds[] = {
    {.kind = PORTICO_UI_ICON_CMD_MOVE, .params = {9.0f, 18.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {15.0f, 12.0f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {9.0f, 6.0f}},
};

/* Check mark: one continuous polyline, deliberately inset from the 24x24 box
 * edges so a stroked render at any size keeps its caps inside the icon box.
 * The long stroke is at ~40 degrees, which stays legible down to 12 device
 * pixels — the size a checkbox draws it at. */
static const portico_ui_icon_cmd k_check_cmds[] = {
    {.kind = PORTICO_UI_ICON_CMD_MOVE, .params = {4.5f, 12.5f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {9.5f, 17.5f}},
    {.kind = PORTICO_UI_ICON_CMD_LINE, .params = {19.5f, 6.5f}},
};

static const portico_ui_icon_desc k_builtin_icons[PORTICO_UI_ICON_BUILTIN_COUNT] = {
    [PORTICO_UI_ICON_NONE] = {},
    [PORTICO_UI_ICON_CHEVRON_UP] =
        {
            .cmds = k_chevron_up_cmds,
            .count = 3u,
            .paint = PORTICO_UI_ICON_PAINT_STROKE,
        },
    [PORTICO_UI_ICON_CHEVRON_DOWN] =
        {
            .cmds = k_chevron_down_cmds,
            .count = 3u,
            .paint = PORTICO_UI_ICON_PAINT_STROKE,
        },
    [PORTICO_UI_ICON_CHEVRON_LEFT] =
        {
            .cmds = k_chevron_left_cmds,
            .count = 3u,
            .paint = PORTICO_UI_ICON_PAINT_STROKE,
        },
    [PORTICO_UI_ICON_CHEVRON_RIGHT] =
        {
            .cmds = k_chevron_right_cmds,
            .count = 3u,
            .paint = PORTICO_UI_ICON_PAINT_STROKE,
        },
    [PORTICO_UI_ICON_CHECK] =
        {
            .cmds = k_check_cmds,
            .count = 3u,
            .paint = PORTICO_UI_ICON_PAINT_STROKE,
        },
};

void portico_ui__icon_registry_init(portico_ui *ui) {
    if (!ui)
        return;
    ui->icons = (portico_ui__icon_registry){};
}

void portico_ui__icon_registry_destroy(portico_ui *ui) {
    if (!ui)
        return;
    for (uint32_t i = 0; i < ui->icons.cap; ++i) {
        portico_ui__icon_slot *slot = &ui->icons.slots[i];
        if (!slot->occupied)
            continue;
        portico_ui__free(ui, slot->cmds);
        portico_ui__free(ui, slot->runs);
        slot->cmds = nullptr;
        slot->runs = nullptr;
        slot->occupied = false;
    }
    portico_ui__free(ui, ui->icons.slots);
    ui->icons = (portico_ui__icon_registry){};
}

static bool decode_registered(const portico_ui *ui, portico_ui_icon_id id,
                              const portico_ui__icon_slot **out_slot) {
    if (!ui || !ui->icons.slots)
        return false;
    uint32_t raw = (uint32_t)id;
    uint32_t gen = raw >> PORTICO_UI_ICON_GEN_SHIFT;
    uint32_t idx = raw & PORTICO_UI_ICON_SLOT_MASK;
    if (gen == 0u || idx >= ui->icons.cap)
        return false;
    const portico_ui__icon_slot *slot = &ui->icons.slots[idx];
    if (!slot->occupied || slot->generation != gen)
        return false;
    if (out_slot)
        *out_slot = slot;
    return true;
}

bool portico_ui__icon_valid(const portico_ui *ui, portico_ui_icon_id id) {
    uint32_t raw = (uint32_t)id;
    if (raw == PORTICO_UI_ICON_NONE)
        return false;
    if (raw < PORTICO_UI_ICON_BUILTIN_COUNT)
        return true;
    return decode_registered(ui, id, nullptr);
}

const portico_ui_icon_desc *portico_ui__icon_desc(const portico_ui *ui, portico_ui_icon_id id) {
    uint32_t raw = (uint32_t)id;
    if (raw == PORTICO_UI_ICON_NONE)
        return nullptr;
    if (raw < PORTICO_UI_ICON_BUILTIN_COUNT)
        return &k_builtin_icons[raw];
    const portico_ui__icon_slot *slot = nullptr;
    if (!decode_registered(ui, id, &slot))
        return nullptr;
    return &slot->desc;
}

PORTICO_UI_API const portico_ui_icon_desc *portico_ui_icon_info(const portico_ui *ui,
                                                                portico_ui_icon_id id) {
    return portico_ui__icon_desc(ui, id);
}

static bool validate_desc(const portico_ui_icon_desc *desc) {
    if (!desc || !desc->cmds || desc->count == 0u || desc->count > PORTICO_UI_ICON_MAX_CMDS)
        return false;
    if (desc->paint > PORTICO_UI_ICON_PAINT_FILL)
        return false;
    for (uint32_t i = 0; i < desc->count; ++i) {
        if (desc->cmds[i].kind > PORTICO_UI_ICON_CMD_RECT)
            return false;
    }
    if (desc->run_count > 0u) {
        if (!desc->runs || desc->run_count > PORTICO_UI_ICON_MAX_RUNS)
            return false;
        for (uint32_t i = 0; i < desc->run_count; ++i) {
            const portico_ui_icon_run *r = &desc->runs[i];
            if (r->count == 0u || r->first_cmd > desc->count ||
                r->count > desc->count - r->first_cmd)
                return false;
            if (r->paint > PORTICO_UI_ICON_PAINT_FILL)
                return false;
        }
    }
    return true;
}

PORTICO_UI_API portico_ui_icon_id portico_ui_icon_register(portico_ui *ui,
                                                           const portico_ui_icon_desc *desc) {
    if (!ui || !validate_desc(desc))
        return PORTICO_UI_ICON_NONE;

    uint32_t slot_idx = UINT32_MAX;
    for (uint32_t i = 0; i < ui->icons.cap; ++i) {
        if (!ui->icons.slots[i].occupied) {
            slot_idx = i;
            break;
        }
    }

    if (slot_idx == UINT32_MAX) {
        if (ui->icons.cap >= PORTICO_UI_ICON_MAX_REGISTERED)
            return PORTICO_UI_ICON_NONE;
        uint32_t new_cap = ui->icons.cap ? ui->icons.cap * 2u : 16u;
        if (new_cap > PORTICO_UI_ICON_MAX_REGISTERED)
            new_cap = PORTICO_UI_ICON_MAX_REGISTERED;
        portico_ui__icon_slot *new_slots =
            portico_ui__alloc(ui, new_cap * sizeof(portico_ui__icon_slot));
        if (!new_slots)
            return PORTICO_UI_ICON_NONE;
        if (ui->icons.slots && ui->icons.cap > 0u) {
            memcpy(new_slots, ui->icons.slots, ui->icons.cap * sizeof(portico_ui__icon_slot));
            portico_ui__free(ui, ui->icons.slots);
        }
        /* The headless allocator is libc malloc, which does not zero: clear the
         * grown tail so every new slot starts unoccupied at generation 0 with no
         * owned buffers. Otherwise a later register can skip a garbage-occupied
         * slot and registry teardown frees its garbage `cmds`/`runs`. */
        memset(new_slots + ui->icons.cap, 0,
               (size_t)(new_cap - ui->icons.cap) * sizeof(portico_ui__icon_slot));
        slot_idx = ui->icons.cap;
        ui->icons.slots = new_slots;
        ui->icons.cap = new_cap;
    }

    portico_ui_icon_cmd *cmds_copy =
        portico_ui__alloc(ui, desc->count * sizeof(portico_ui_icon_cmd));
    if (!cmds_copy)
        return PORTICO_UI_ICON_NONE;
    memcpy(cmds_copy, desc->cmds, desc->count * sizeof(portico_ui_icon_cmd));

    portico_ui_icon_run *runs_copy = nullptr;
    if (desc->run_count > 0u) {
        runs_copy = portico_ui__alloc(ui, desc->run_count * sizeof(portico_ui_icon_run));
        if (!runs_copy) {
            portico_ui__free(ui, cmds_copy);
            return PORTICO_UI_ICON_NONE;
        }
        memcpy(runs_copy, desc->runs, desc->run_count * sizeof(portico_ui_icon_run));
    }

    portico_ui__icon_slot *slot = &ui->icons.slots[slot_idx];
    uint32_t gen = slot->generation + 1u;
    if (gen == 0u || gen > 0xFFFFu)
        gen = 1u;

    slot->generation = gen;
    slot->occupied = true;
    slot->cmds = cmds_copy;
    slot->runs = runs_copy;
    slot->desc = (portico_ui_icon_desc){
        .cmds = cmds_copy,
        .count = desc->count,
        .runs = runs_copy,
        .run_count = desc->run_count,
        .paint = desc->paint,
    };

    return (portico_ui_icon_id)((gen << PORTICO_UI_ICON_GEN_SHIFT) | slot_idx);
}

PORTICO_UI_API void portico_ui_icon_unregister(portico_ui *ui, portico_ui_icon_id id) {
    if (!ui || !ui->icons.slots)
        return;
    uint32_t raw = (uint32_t)id;
    uint32_t gen = raw >> PORTICO_UI_ICON_GEN_SHIFT;
    uint32_t idx = raw & PORTICO_UI_ICON_SLOT_MASK;
    if (gen == 0u || idx >= ui->icons.cap)
        return;
    portico_ui__icon_slot *slot = &ui->icons.slots[idx];
    if (!slot->occupied || slot->generation != gen)
        return;

    portico_ui__icon_mask_evict(ui, id);
    portico_ui__free(ui, slot->cmds);
    portico_ui__free(ui, slot->runs);
    slot->cmds = nullptr;
    slot->runs = nullptr;
    slot->desc = (portico_ui_icon_desc){};
    slot->occupied = false;
}
