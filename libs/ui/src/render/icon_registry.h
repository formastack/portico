#ifndef PORTICO_UI_RENDER_ICON_REGISTRY_H
#define PORTICO_UI_RENDER_ICON_REGISTRY_H

#include <portico/ui.h>

/* Upper bound on the paint runs one icon may resolve to. */
#define PORTICO_UI_ICON_MAX_RUNS 64u

/* Per-context registered vector icon slot (icon_registry.c). */
typedef struct portico_ui__icon_slot {
    uint32_t generation;
    bool occupied;
    portico_ui_icon_cmd *cmds;
    portico_ui_icon_run *runs;
    portico_ui_icon_desc desc;
} portico_ui__icon_slot;

void portico_ui__icon_registry_init(portico_ui *ui);
void portico_ui__icon_registry_destroy(portico_ui *ui);
bool portico_ui__icon_valid(const portico_ui *ui, portico_ui_icon_id id);
const portico_ui_icon_desc *portico_ui__icon_desc(const portico_ui *ui, portico_ui_icon_id id);

#endif
