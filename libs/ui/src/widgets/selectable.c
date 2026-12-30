/* selectable.c — selectable list/tree row item */

#include "../input/input.h"
#include "../internal.h"
#include "../render/icon_registry.h"
#include "../skin/skin.h"
#include "../style/style.h"
#include "../text/seam.h"

portico_ui_response portico_ui_selectable(portico_ui *ui, const portico_ui_selectable_opts *opts) {
    portico_ui_selectable_opts default_opts = {};
    if (!opts)
        opts = &default_opts;

    portico_ui__apply_box(ui, opts->box);
    const portico_ui_theme *t = &ui->theme;
    bool disabled = ui->next_disabled;
    for (portico_ui_node *parent = portico_ui__open_container(ui); parent; parent = parent->parent)
        disabled = disabled || parent->box_disabled;
    ui->next_disabled = false;
    ui->next_error = false;

    portico_ui_style eff = portico_ui__style_effective(ui);
    const char *label = opts->label ? opts->label : "";
    portico_ui_id id = portico_ui__gen_id(ui, opts->box.id, label, "selectable");
    /* The whole label keyed the id; only its visible prefix is drawn,
     * measured and announced (ADR-0026 "##key" suffix). */
    label = portico_ui__key_label(ui, label);
    portico_ui_node *n = portico_ui__store_touch(ui, id);
    if (!n)
        return (portico_ui_response){};

    portico_ui__link_child(ui, n);
    portico_ui__node_box(ui, n, &opts->box);
    n->is_container = false;

    float font_size = portico_ui__style_font_size(ui, &eff, t);
    /* Asymmetric row inset matching button and textedit: horizontal inset uses
     * `padding` (12px default) so stacked search inputs, buttons, and sidebar
     * rows lock onto one vertical text rail, while vertical inset uses `gap`
     * (8px default) so list rows stay compact (~30px at default 14px font)
     * rather than inflating into tall container slabs. */
    float pad_x = portico_ui__style_padding(&eff, t);
    float pad_v = (eff.fields & PORTICO_UI_STYLE_GAP) ? eff.gap : t->gap;
    float text_weight = opts->selected ? portico_ui__font_weight_medium(t) : t->font_weight;
    portico_ui_text_metrics tm = portico_ui__text_measure(ui, label, font_size, text_weight);

    portico_ui_response r = portico_ui__interact(ui, n, true, true, disabled);
    if (opts->selected)
        r.state |= PORTICO_UI_STATE_SELECTED;

    portico_ui_style_resolved rs = portico_ui__style_resolve(ui, &eff, t, r.state);
    float resolved_icon_size = opts->icon_size > 0.0f ? opts->icon_size : rs.icon_size;
    bool has_icon = portico_ui__icon_valid(ui, opts->icon);
    float icon_size = has_icon ? resolved_icon_size : 0.0f;
    float icon_gap = has_icon ? (rs.gap > 0.0f ? rs.gap : 8.0f) : 0.0f;
    float content_w = icon_size + icon_gap + tm.width;
    float w = (n->fixed_w > 0) ? n->fixed_w : content_w + 2.0f * pad_x;
    float h = (n->fixed_h > 0) ? n->fixed_h : font_size + 2.0f * pad_v;
    n->measured = (optics_gfx_point){w, h};

    uint32_t sem_flags = (r.focused ? PORTICO_UI_A11Y_FOCUSED : 0) |
                         (disabled ? PORTICO_UI_A11Y_DISABLED : 0) |
                         (opts->selected ? PORTICO_UI_A11Y_CHECKED : 0);
    portico_ui__node_semantics(ui, n, PORTICO_UI_ROLE_BUTTON, label, nullptr, sem_flags);

    if (!disabled) {
        float dt = ui->input.dt_seconds;
        if (portico_ui__tracks_hover(ui, PORTICO_UI_WIDGET_SELECTABLE, &rs) || n->motion_observed) {
            n->hover_t = portico_ui__approach(ui, n->hover_t, r.hovered ? 1.0f : 0.0f, dt, 14.0f);
        } else {
            n->hover_t = 0.0f;
        }
        n->active_t =
            portico_ui__approach(ui, n->active_t, (ui->active_id == id) ? 1.0f : 0.0f, dt, 18.0f);
        /* AUTO keeps the context policy applied by portico_ui__interact. */
        if (opts->cursor == PORTICO_UI_CURSOR_POLICY_ARROW)
            portico_ui__node_set_cursor(n, PORTICO_UI_CURSOR_DEFAULT);
        else if (opts->cursor == PORTICO_UI_CURSOR_POLICY_POINTER)
            portico_ui__node_set_cursor(n, PORTICO_UI_CURSOR_POINTER);
    }
    r.hover_t = n->hover_t;
    r.active_t = n->active_t;

    portico_ui__skin_emit(ui, n,
                          &(portico_ui_widget_record){
                              .kind = PORTICO_UI_WIDGET_SELECTABLE,
                              .state = r.state,
                              .bounds = {0, 0, w, h},
                              .last_bounds = n->prev_rect,
                              .style = rs,
                              .style_fields = eff.fields,
                              .hover_t = n->hover_t,
                              .active_t = n->active_t,
                              .content =
                                  {
                                      .label = label,
                                      .text = tm,
                                      .text_weight = text_weight,
                                      .overflow = opts->overflow,
                                      .icon = opts->icon,
                                      .glyph_size = icon_size,
                                  },
                          });

    ui->last_response = r;
    return r;
}
