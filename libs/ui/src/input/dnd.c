/* dnd.c — Immediate-mode Drag-and-Drop support for ui. (ADR-0086) */

#include "../internal.h"
#include "input.h"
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

    if (ui->dnd_source.source_id != desc->id)
        return false;
    if (ui->dnd_source.active)
        return true;
    if (ui->active_id != desc->id || !ui->input.mouse_down[0])
        return false;

    float dx = (float)(ui->input.cursor.x - ui->dnd_source.press_pos.x);
    float dy = (float)(ui->input.cursor.y - ui->dnd_source.press_pos.y);
    if (dx * dx + dy * dy < PORTICO_UI_DRAG_THRESHOLD_SQ)
        return false;

    /* One attempt per press. The host owns any copy needed after this call. */
    const uint32_t actions = desc->actions ? desc->actions : PORTICO_UI_DND_ACTION_COPY;
    if (!desc->text || !desc->text_len || !ui->dnd_host.start_drag ||
        ui->dnd_host.start_drag(desc->text, desc->text_len, actions, ui->dnd_host.user) != 0) {
        ui->dnd_source.source_id = 0;
        return false;
    }
    ui->dnd_source.active = true;
    return true;
}

bool portico_ui_dnd_drop_target(portico_ui *ui, const portico_ui_dnd_drop_target_opts *opts) {
    if (opts && opts->out_info)
        *opts->out_info = (portico_ui_dnd_drop_info){};
    if (!ui || !opts || !opts->id || !(opts->accepted_actions & PORTICO_UI_DND_ACTION_COPY))
        return false;

    portico_ui_node *n = portico_ui_find(ui, opts->id);
    if (!n || !n->has_prev)
        return false;

    /* A transfer may finish after the pointer has left the drop zone. */
    const bool hovered = portico_ui__snapshot_hit(n, ui->input.cursor);
    const bool dropped_here = ui->dnd_drop.dropped && ui->frame <= ui->dnd_drop.drop_frame + 1 &&
                              portico_ui__snapshot_hit(n, ui->dnd_drop.drop_pos);

    if (opts->out_info) {
        const optics_gfx_point p = dropped_here ? ui->dnd_drop.drop_pos : ui->input.cursor;
        const optics_gfx_rect b = n->prev_rect;
        opts->out_info->is_hovered = hovered;
        opts->out_info->is_dropped = dropped_here;
        opts->out_info->drop_pos = (optics_gfx_point){p.x - b.x, p.y - b.y};
        opts->out_info->action =
            dropped_here ? PORTICO_UI_DND_ACTION_COPY : PORTICO_UI_DND_ACTION_NONE;
    }

    return hovered || dropped_here;
}

void portico_ui_deliver_drop(portico_ui *ui, const portico_ui_deliver_drop_opts *opts) {
    if (!ui || !opts || !opts->payload || !opts->len || opts->len >= sizeof(ui->dnd_drop.drop_buf))
        return;
    memcpy(ui->dnd_drop.drop_buf, opts->payload, opts->len);
    ui->dnd_drop.drop_buf[opts->len] = '\0';
    ui->dnd_drop.drop_len = (uint32_t)opts->len;
    ui->dnd_drop.drop_pos = opts->pos;
    ui->dnd_drop.drop_frame = ui->frame;
    ui->dnd_drop.dropped = true;
}

uint32_t portico_ui_take_drop(portico_ui *ui, const portico_ui_take_drop_opts *opts) {
    if (!ui || !opts || !ui->dnd_drop.drop_len)
        return 0;
    if (!opts->dst && !opts->cap)
        return ui->dnd_drop.drop_len;
    if (!opts->dst || !opts->cap)
        return 0;

    const uint32_t n = (uint32_t)portico_ui__utf8_prefix(ui->dnd_drop.drop_buf,
                                                         ui->dnd_drop.drop_len, opts->cap - 1);
    memcpy(opts->dst, ui->dnd_drop.drop_buf, n);
    opts->dst[n] = '\0';
    ui->dnd_drop.drop_len = 0;
    ui->dnd_drop.dropped = false;
    return n;
}
