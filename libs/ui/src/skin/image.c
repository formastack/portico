/* skin/image.c — default image skin (ADR-0059). */

#include "../render/drawlist.h"
#include "skin.h"

void portico_ui__skin_image(portico_ui *ui, portico_ui_node *n,
                            const portico_ui_widget_record *rec) {
    const portico_ui_style_resolved *rs = &rec->style;
    optics_gfx_color tint =
        (rec->content.tint == 0) ? optics_gfx_color_rgba(255, 255, 255, 255) : rec->content.tint;

    /* Rounded corners are opt-in through an explicit per-call or scoped
     * CORNER_RADIUS atom: the theme's control radius would otherwise round
     * every thumbnail and texture preview that has always been square. */
    float radius = (rec->style_fields & PORTICO_UI_STYLE_CORNER_RADIUS) ? rs->corner_radius : 0.0f;
    if (radius < 0.0f)
        radius = 0.0f;

    portico_ui__drawlist_push(ui, n,
                              (portico_ui_draw_cmd){
                                  .kind = PORTICO_UI_DRAW_IMAGE,
                                  .rel = {0, 0, 0, 0},
                                  .color = tint,
                                  .outline_color = rs->outline_color,
                                  .outline_width = rs->outline_width,
                                  .corner_radii = {radius, radius, radius, radius},
                                  .image = rec->content.image,
                                  .image_fit = rec->content.image_fit,
                                  .image_revision = rec->content.image_revision,
                              });
}
