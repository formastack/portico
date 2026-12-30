/* separator.c — horizontal or vertical dividing line */

#include "../internal.h"
#include "../skin/skin.h"
#include "../store/node.h"
#include "../style/style.h"

portico_ui_response portico_ui_separator(portico_ui *ui, const portico_ui_separator_opts *opts) {
    portico_ui_separator_opts default_opts = {};
    if (!opts)
        opts = &default_opts;

    portico_ui__apply_box(ui, opts->box);
    portico_ui_style eff = portico_ui__style_effective(ui);
    portico_ui_style_resolved rs = portico_ui__style_resolve(ui, &eff, &ui->theme, 0);
    portico_ui_id id = portico_ui__gen_id(ui, opts->box.id, nullptr, "separator");
    portico_ui_node *n = portico_ui__store_touch(ui, id);
    if (!n)
        return (portico_ui_response){};

    portico_ui__link_child(ui, n);
    portico_ui__node_box(ui, n, &opts->box);
    n->is_container = false;

    portico_ui_node *parent = portico_ui__open_container(ui);
    bool is_vert = (opts->axis == PORTICO_UI_COLUMN) ||
                   (opts->axis == 0 && parent && parent->axis == PORTICO_UI_ROW);

    float th = opts->thickness > 0.0f ? opts->thickness : 1.0f;
    float w = is_vert ? th : 0.0f;
    float h = is_vert ? 0.0f : th;
    if (n->fixed_w > 0)
        w = n->fixed_w;
    if (n->fixed_h > 0)
        h = n->fixed_h;
    n->measured = (optics_gfx_point){w, h};

    portico_ui__skin_emit(ui, n,
                          &(portico_ui_widget_record){
                              .kind = PORTICO_UI_WIDGET_SEPARATOR,
                              .state = 0,
                              .bounds = {0, 0, w, h},
                              .last_bounds = n->prev_rect,
                              .style = rs,
                              .style_fields = eff.fields,
                              .content = {.vertical = is_vert},
                          });

    portico_ui_response r = (portico_ui_response){.id = id, .rect = n->prev_rect};
    ui->last_response = r;
    return r;
}
