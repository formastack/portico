#ifndef PORTICO_UI_SKIN_SKIN_H
#define PORTICO_UI_SKIN_SKIN_H

#include <portico/ui.h>

/* skins (skin/, ADR-0059) — the emission phase of migrated widgets.
 * portico_ui__skin_emit runs the context override (portico_ui_set_skin), else the
 * built-in default. The portico_ui__skin_* set is the built-in default table
 * behind portico_ui_default_skin. */
void portico_ui__skin_emit(portico_ui *ui, portico_ui_node *n, const portico_ui_widget_record *rec);

void portico_ui__skin_label(portico_ui *ui, portico_ui_node *n,
                            const portico_ui_widget_record *rec);
void portico_ui__skin_icon(portico_ui *ui, portico_ui_node *n, const portico_ui_widget_record *rec);
void portico_ui__skin_image(portico_ui *ui, portico_ui_node *n,
                            const portico_ui_widget_record *rec);
void portico_ui__skin_separator(portico_ui *ui, portico_ui_node *n,
                                const portico_ui_widget_record *rec);
void portico_ui__skin_button(portico_ui *ui, portico_ui_node *n,
                             const portico_ui_widget_record *rec);
void portico_ui__skin_checkbox(portico_ui *ui, portico_ui_node *n,
                               const portico_ui_widget_record *rec);
void portico_ui__skin_selectable(portico_ui *ui, portico_ui_node *n,
                                 const portico_ui_widget_record *rec);
void portico_ui__skin_slider(portico_ui *ui, portico_ui_node *n,
                             const portico_ui_widget_record *rec);
void portico_ui__skin_textedit(portico_ui *ui, portico_ui_node *n,
                               const portico_ui_widget_record *rec);

/* scrollbar chrome (skin/scrollbar.c, ADR-0059) — the drawlist-finalize
 * walk that emits scrollbars for solved scroll containers (placed
 * subtrees included: they live in the one tree now, ADR-0060). Runs in
 * portico_ui_end after layout and placement, before damage tracking; also
 * persists the thumb geometry next frame's thumb hit-testing reads. */
void portico_ui__scrollbars_emit(portico_ui *ui);

#endif
