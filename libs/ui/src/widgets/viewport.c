/* viewport.c — embedded immutable gfx display-list viewport widget (ADR-0181).
 *
 * Bridges host-recorded vector/text scenes directly into portico-ui's retained
 * scene graph so layout, clipping, focus, cursor hints, and regional damage
 * tracking operate identically on chrome and custom-rendered surfaces.
 *
 * The list is always clipped to the solved viewport rect: that rect is the
 * command's paint extent, so damage tracking and culling describe exactly the
 * pixels the list can touch. Lifetime is owned by the frame reference ledger
 * (portico_ui__drawlist_push retains the list), never by the caller. */

#include "../input/input.h"
#include "../internal.h"
#include "../render/drawlist.h"

portico_ui_response portico_ui_viewport(portico_ui *ui, const portico_ui_viewport_opts *opts) {
    portico_ui_viewport_opts default_opts = {};
    if (!opts)
        opts = &default_opts;

    portico_ui__apply_box(ui, opts->box);
    bool disabled = ui->next_disabled;
    for (portico_ui_node *parent = portico_ui__open_container(ui); parent; parent = parent->parent)
        disabled = disabled || parent->box_disabled;
    ui->next_disabled = false;
    ui->next_error = false;

    portico_ui_id id = portico_ui__gen_id(ui, opts->box.id, nullptr, "viewport");
    portico_ui_node *n = portico_ui__store_touch(ui, id);
    if (!n)
        return (portico_ui_response){};

    portico_ui__link_child(ui, n);
    portico_ui__node_box(ui, n, &opts->box);
    n->is_container = false;

    float w = n->fixed_w > 0.0f ? n->fixed_w : (n->min_w > 0.0f ? n->min_w : 0.0f);
    float h = n->fixed_h > 0.0f ? n->fixed_h : (n->min_h > 0.0f ? n->min_h : 0.0f);
    n->measured = (optics_gfx_point){w, h};

    portico_ui_response r = portico_ui__interact(ui, n, opts->focusable, opts->focusable, disabled);
    if (!disabled && opts->cursor != PORTICO_UI_CURSOR_DEFAULT) {
        portico_ui__node_set_cursor(n, opts->cursor);
    }

    uint32_t sem_flags =
        (r.focused ? PORTICO_UI_A11Y_FOCUSED : 0u) | (disabled ? PORTICO_UI_A11Y_DISABLED : 0u);
    portico_ui__node_semantics(ui, n, PORTICO_UI_ROLE_GROUP,
                               opts->box.id ? opts->box.id : "viewport", nullptr, sem_flags);

    if ((opts->bg >> 24) != 0) {
        portico_ui__drawlist_push(
            ui, n,
            (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_RECT,
                                  .rel = {0, 0, 0, 0},
                                  .color = opts->bg,
                                  .corner_radii = opts->corner_radii,
                                  .corner_curvature = opts->corner_curvature});
    }

    if (opts->list) {
        portico_ui__drawlist_push(ui, n,
                                  (portico_ui_draw_cmd){
                                      .kind = PORTICO_UI_DRAW_DISPLAY_LIST,
                                      .rel = {0, 0, 0, 0},
                                      .corner_radii = opts->corner_radii,
                                      .corner_curvature = opts->corner_curvature,
                                      .display_list = opts->list,
                                      .display_list_revision = opts->revision,
                                  });
    }

    if ((opts->border >> 24) != 0 && opts->border_width > 0.0f) {
        portico_ui__drawlist_push(ui, n,
                                  (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_BORDER,
                                                        .rel = {0, 0, 0, 0},
                                                        .color = opts->border,
                                                        .corner_radii = opts->corner_radii,
                                                        .corner_curvature = opts->corner_curvature,
                                                        .width = opts->border_width,
                                                        .border_edges = opts->border_edges});
    }

    ui->last_response = r;
    return r;
}
