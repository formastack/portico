/* icon.c — bare vector icon rendering */

#include "../internal.h"
#include "../render/icon_registry.h"
#include "../skin/skin.h"
#include "../store/node.h"
#include "../style/style.h"

portico_ui_response portico_ui_icon(portico_ui *ui, const portico_ui_icon_opts *opts) {
    portico_ui_icon_opts default_opts = {};
    if (!opts)
        opts = &default_opts;

    if (!portico_ui__icon_valid(ui, opts->id))
        return (portico_ui_response){};

    portico_ui__apply_box(ui, opts->box);
    const portico_ui_theme *t = &ui->theme;
    ui->next_disabled = false;
    ui->next_error = false;
    portico_ui_style eff = portico_ui__style_effective(ui);

    portico_ui_id nid = portico_ui__gen_id(ui, opts->box.id, nullptr, "icon");
    portico_ui_node *n = portico_ui__store_touch(ui, nid);
    if (!n)
        return (portico_ui_response){};

    portico_ui__link_child(ui, n);
    portico_ui__node_box(ui, n, &opts->box);
    n->is_container = false;

    float glyph = opts->size > 0 ? opts->size : portico_ui__style_font_size(ui, &eff, t);
    float bw = n->fixed_w > 0 ? n->fixed_w : glyph;
    float bh = n->fixed_h > 0 ? n->fixed_h : glyph;
    n->measured = (optics_gfx_point){bw, bh};

    portico_ui_style_resolved rs = portico_ui__style_resolve(ui, &eff, t, 0);
    if ((opts->color & 0xFF000000u) != 0)
        rs.fg = opts->color;

    portico_ui__skin_emit(ui, n,
                          &(portico_ui_widget_record){
                              .kind = PORTICO_UI_WIDGET_ICON,
                              .state = 0,
                              .bounds = {0, 0, bw, bh},
                              .last_bounds = n->prev_rect,
                              .style = rs,
                              .style_fields = eff.fields,
                              .content =
                                  {
                                      .icon = opts->id,
                                      .glyph_size = glyph,
                                  },
                          });

    portico_ui_response r = (portico_ui_response){.id = nid, .rect = n->prev_rect};
    ui->last_response = r;
    return r;
}
