#ifndef PORTICO_UI_RENDER_DAMAGE_H
#define PORTICO_UI_RENDER_DAMAGE_H

#include <portico/ui.h>

/* Mark visual revisions after layout and text fitting, before ghost capture. */
void portico_ui__mark_dirty(portico_ui *ui);

/* Cache regional damage once ghost lifetimes and generation have advanced. */
void portico_ui__cache_damage(portico_ui *ui);

#endif
