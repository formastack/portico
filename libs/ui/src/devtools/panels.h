#ifndef PORTICO_UI_DEVTOOLS_PANELS_H
#define PORTICO_UI_DEVTOOLS_PANELS_H

#include <portico/ui/devtools.h>

static inline optics_gfx_corner_radii dt_radii(float r) {
    return optics_gfx_corner_radii_all(r, r, r, r);
}

/* ---- Theme-adaptive palette --------------------------------------- */

typedef struct dt_palette {
    optics_gfx_color surface;
    optics_gfx_color header;
    optics_gfx_color card;
    optics_gfx_color well;
    optics_gfx_color border;
    optics_gfx_color text;
    optics_gfx_color text_dim;
    optics_gfx_color text_muted;
    optics_gfx_color blue;
    optics_gfx_color blue_soft;
    optics_gfx_color cyan;
    optics_gfx_color amber;
    optics_gfx_color amber_soft;
    optics_gfx_color green;
    optics_gfx_color green_soft;
    optics_gfx_color red;
} dt_palette;

static inline bool dt_is_inside(portico_ui_node *node, portico_ui_id ancestor) {
    if (!ancestor)
        return false;
    for (portico_ui_node *n = node; n; n = portico_ui_node_parent(n)) {
        if (portico_ui_node_id(n) == ancestor)
            return true;
    }
    return false;
}

const char *portico_ui__devtools_role_name(portico_ui_role role);
void portico_ui__devtools_section_header(portico_ui *ui, const dt_palette *p, const char *title);
void portico_ui__devtools_card_begin(portico_ui *ui, const dt_palette *p, const char *id);
void portico_ui__devtools_kv_row(portico_ui *ui, const dt_palette *p, const char *key,
                                 const char *val);
void portico_ui__devtools_elements(portico_ui *ui, const dt_palette *p,
                                   portico_ui_devtools_state *st, optics_gfx_rect panel_rect,
                                   bool focus_selection);
void portico_ui__devtools_rendering(portico_ui *ui, const dt_palette *p,
                                    portico_ui_devtools_state *st,
                                    const portico_ui_devtools_metrics *m);
void portico_ui__devtools_frame(portico_ui *ui, const dt_palette *p,
                                const portico_ui_devtools_state *st,
                                const portico_ui_devtools_metrics *m);
void portico_ui__devtools_input_a11y(portico_ui *ui, const dt_palette *p,
                                     portico_ui_devtools_state *st);

#endif
