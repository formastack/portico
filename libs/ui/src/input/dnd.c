/* dnd.c — Immediate-mode Drag-and-Drop support for ui. (ADR-0086) */

#include "../internal.h"
#include "../layout/geometry.h"
#include "../store/node.h"
#include <string.h>

#define PORTICO_UI_DRAG_THRESHOLD_SQ 196.0f /* 14px Euclidean movement threshold */

bool portico_ui_dnd_source(portico_ui *ui, const portico_ui_dnd_source_desc *desc) {
    if (!ui || !desc || !desc->id)
        return false;

    portico_ui_node *n = portico_ui_find(ui, desc->id);
    if (!n)
        return false;

    /* When pointer is pressed on this node, register potential drag origin */
    if (ui->active_id == desc->id && ui->input.mouse_pressed[0]) {
        ui->dnd_source.press_pos = ui->input.cursor;
        ui->dnd_source.source_id = desc->id;
        ui->dnd_source.active = false;
    }

    if (ui->active_id == desc->id && ui->input.mouse_down[0]) {
        if (!ui->dnd_source.active && ui->dnd_source.source_id == desc->id) {
            float dx = (float)(ui->input.cursor.x - ui->dnd_source.press_pos.x);
            float dy = (float)(ui->input.cursor.y - ui->dnd_source.press_pos.y);
            if ((dx * dx + dy * dy) >= PORTICO_UI_DRAG_THRESHOLD_SQ) {
                ui->dnd_source.active = true;
                ui->dnd_source.drag_actions = desc->actions ? desc->actions : 1 /* COPY */;
                ui->dnd_source.preview_rect = desc->preview_rect;
                if (desc->text && desc->text_len) {
                    size_t cp = desc->text_len < (sizeof(ui->dnd_source.drag_text) - 1)
                                    ? desc->text_len
                                    : (sizeof(ui->dnd_source.drag_text) - 1);
                    memcpy(ui->dnd_source.drag_text, desc->text, cp);
                    ui->dnd_source.drag_text[cp] = '\0';
                    ui->dnd_source.drag_text_len = (uint32_t)cp;
                } else {
                    ui->dnd_source.drag_text[0] = '\0';
                    ui->dnd_source.drag_text_len = 0;
                }

                if (ui->dnd_host.start_drag) {
                    ui->dnd_host.start_drag(ui->dnd_source.drag_text, ui->dnd_source.drag_text_len,
                                            ui->dnd_source.drag_actions, ui->dnd_host.user);
                }
            }
        }
    }

    return ui->dnd_source.active && (ui->dnd_source.source_id == desc->id);
}

bool portico_ui_dnd_drop_target(portico_ui *ui, const portico_ui_dnd_drop_target_opts *opts) {
    if (!ui || !opts || !opts->id)
        return false;

    portico_ui_node *n = portico_ui_find(ui, opts->id);
    if (!n || !n->has_prev)
        return false;

    optics_gfx_rect b = n->prev_rect;
    optics_gfx_point p = ui->input.cursor;
    bool in_bounds = portico_ui__point_in(p, b);

    /* Check if a platform drop occurred inside this node's bounds */
    bool dropped_here = false;
    if (ui->dnd_drop.dropped && (ui->frame <= ui->dnd_drop.drop_frame + 1)) {
        optics_gfx_point dp = ui->dnd_drop.drop_pos;
        if (portico_ui__point_in(dp, b)) {
            dropped_here = true;
            in_bounds = true;
            p = dp;
        }
    }

    if (opts->out_info) {
        opts->out_info->is_hovered = in_bounds;
        opts->out_info->is_dropped = dropped_here;
        opts->out_info->drop_pos = (optics_gfx_point){p.x - b.x, p.y - b.y};
        opts->out_info->action = opts->accepted_actions;
    }

    return in_bounds;
}

void portico_ui_deliver_drop(portico_ui *ui, const portico_ui_deliver_drop_opts *opts) {
    if (!ui || !opts || !opts->payload || !opts->len)
        return;

    const size_t cp =
        portico_ui__utf8_prefix(opts->payload, opts->len, sizeof(ui->dnd_drop.drop_buf) - 1);
    memcpy(ui->dnd_drop.drop_buf, opts->payload, cp);
    ui->dnd_drop.drop_buf[cp] = '\0';
    ui->dnd_drop.drop_len = (uint32_t)cp;
    ui->dnd_drop.drop_pos = opts->pos;
    ui->dnd_drop.drop_frame = ui->frame;
    ui->dnd_drop.dropped = true;
}

uint32_t portico_ui_take_drop(portico_ui *ui, const portico_ui_take_drop_opts *opts) {
    if (!ui || !opts || !opts->dst || opts->cap == 0 || !ui->dnd_drop.drop_len)
        return 0;

    const uint32_t n = (uint32_t)portico_ui__utf8_prefix(ui->dnd_drop.drop_buf,
                                                         ui->dnd_drop.drop_len, opts->cap - 1);
    memcpy(opts->dst, ui->dnd_drop.drop_buf, n);
    opts->dst[n] = '\0';
    ui->dnd_drop.drop_len = 0;
    ui->dnd_drop.dropped = false;
    return n;
}
