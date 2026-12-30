#ifndef PORTICO_UI_LAYOUT_SOLVE_H
#define PORTICO_UI_LAYOUT_SOLVE_H

#include <portico/ui.h>

/* layout strategies: 1D flex (flex.c) and 2D grid (grid.c) */
void portico_ui__layout_solve(portico_ui *ui);
void portico_ui__scroll_clamp(portico_ui *ui);
void portico_ui__arrange_node(portico_ui_node *n, optics_gfx_rect rect);
optics_gfx_rect portico_ui__resolve_abs_rect(const portico_ui *ui, const portico_ui_node *n);
optics_gfx_point portico_ui__flex_measure(portico_ui_node *n);
void portico_ui__flex_arrange(portico_ui_node *n, optics_gfx_rect inner);
optics_gfx_point portico_ui__grid_measure(portico_ui_node *n);
void portico_ui__grid_arrange(portico_ui_node *n, optics_gfx_rect inner);
optics_gfx_point portico_ui__stack_measure(portico_ui_node *n);
void portico_ui__stack_arrange(portico_ui_node *n, optics_gfx_rect inner);

void portico_ui__label_reflow(portico_ui_node *n, float avail_w);

#endif
