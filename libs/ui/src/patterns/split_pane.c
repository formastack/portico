/* split_pane.c — interactive pane boundary (ADR-0188). */

#include "../input/input.h"
#include "../internal.h"
#include "../render/drawlist.h"
#include "../style/style.h"
#include <portico/ui/patterns.h>

#define PORTICO_UI_SPLIT_KEY_STEP 8.0f

typedef struct split_drag {
    float start_cursor;
    float start_size;
    bool dragging;
} split_drag;

bool portico_ui_split_handle(portico_ui *ui, const char *id, float *size,
                             const portico_ui_split_opts *opts) {
    if (!ui || !size)
        return false;
    const portico_ui_split_opts o = opts ? *opts : (portico_ui_split_opts){};
    const bool side_by_side = o.axis != PORTICO_UI_COLUMN;
    const float min_s = o.min_size > 0.0f ? o.min_size : 120.0f;
    const float max_s = o.max_size > min_s ? o.max_size : 600.0f;
    const float line = o.handle_width > 0.0f ? o.handle_width : 1.0f;
    const float slop = o.hit_expand > 0.0f ? o.hit_expand : 3.0f;
    const float strip = line + 2.0f * slop;

    portico_ui_push_id(ui, id ? id : "split");
    const portico_ui_id hit_id = portico_ui__gen_widget_id(ui, "split_hit");
    portico_ui_pop_id(ui);
    portico_ui_node *hit = portico_ui__store_touch(ui, hit_id);
    if (!hit)
        return false;

    portico_ui__link_child(ui, hit);
    hit->place = PORTICO_UI_PLACE_SPLIT;
    hit->axis = side_by_side ? PORTICO_UI_ROW : PORTICO_UI_COLUMN;
    hit->fixed_w = side_by_side ? strip : 0.0f;
    hit->fixed_h = side_by_side ? 0.0f : strip;
    bool disabled = false;
    for (const portico_ui_node *parent = hit->parent; parent; parent = parent->parent)
        disabled = disabled || parent->box_disabled;
    hit->box_disabled = disabled;
    portico_ui_response r = portico_ui__interact(ui, hit, true, true, disabled);
    /* Split handles are drag boundaries, never click buttons on drag release. */
    portico_ui__feedback_drop(ui, hit->id, PORTICO_UI_FEEDBACK_CLICK);
    portico_ui__node_semantics(ui, hit, PORTICO_UI_ROLE_BUTTON, "Resize", nullptr,
                               (r.focused ? PORTICO_UI_A11Y_FOCUSED : 0) |
                                   (disabled ? PORTICO_UI_A11Y_DISABLED : 0));
    split_drag *drag = portico_ui_node_state(hit, sizeof(split_drag), nullptr);

    const portico_ui_style scope = portico_ui__style_scope_merged(ui);
    const bool focus_visible = (r.state & PORTICO_UI_STATE_FOCUS_VISIBLE) != 0;
    optics_gfx_color color = (scope.fields & PORTICO_UI_STYLE_BORDER) ? scope.border : 0;
    if (focus_visible)
        color = (scope.fields & PORTICO_UI_STYLE_ACCENT) ? scope.accent : ui->theme.color_accent;
    if ((color >> 24) != 0) {
        /* Keep the optional stroke inside the preceding pane's edge. */
        const float offset = -line * 0.5f;
        const optics_gfx_rect rect = side_by_side ? (optics_gfx_rect){offset, 0, line, 0}
                                                  : (optics_gfx_rect){0, offset, 0, line};
        portico_ui__drawlist_push(ui, hit,
                                  (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_RECT,
                                                        .rel = rect,
                                                        .color = color,
                                                        .center_x = side_by_side,
                                                        .center_y = !side_by_side});
    }

    const float previous_size = *size;
    const float cursor = side_by_side ? ui->input.cursor.x : ui->input.cursor.y;
    bool changed = false;
    if (drag && r.pressed) {
        r.state |= PORTICO_UI_STATE_DRAGGED;
        if (!drag->dragging) {
            *drag = (split_drag){.start_cursor = cursor, .start_size = *size, .dragging = true};
        }
        float s = drag->start_size + (cursor - drag->start_cursor);
        s = s < min_s ? min_s : (s > max_s ? max_s : s);
        if (s != *size) {
            *size = s;
            changed = true;
        }
    } else if (drag) {
        drag->dragging = false;
    }
    ui->last_response = r;
    if (r.focused && !r.pressed) {
        const int less = side_by_side ? PORTICO_UI_KEY_LEFT : PORTICO_UI_KEY_UP;
        const int more = side_by_side ? PORTICO_UI_KEY_RIGHT : PORTICO_UI_KEY_DOWN;
        for (uint32_t k = 0; k < ui->input.key_count; k++) {
            const portico_ui_key_event ev = ui->input.keys[k];
            if (!ev.pressed || ui->key_consumed[k])
                continue;
            float s = *size;
            if (ev.key == less)
                s -= PORTICO_UI_SPLIT_KEY_STEP;
            else if (ev.key == more)
                s += PORTICO_UI_SPLIT_KEY_STEP;
            else if (ev.key == PORTICO_UI_KEY_HOME)
                s = min_s;
            else if (ev.key == PORTICO_UI_KEY_END)
                s = max_s;
            else
                continue;
            ui->key_consumed[k] = 1;
            s = s < min_s ? min_s : (s > max_s ? max_s : s);
            if (s != *size) {
                *size = s;
                changed = true;
            }
        }
    }
    if (!disabled) {
        const portico_ui_cursor_hint resize_cursor =
            side_by_side ? PORTICO_UI_CURSOR_RESIZE_EW : PORTICO_UI_CURSOR_RESIZE_NS;
        portico_ui__node_set_cursor(hit, resize_cursor);
        if (r.pressed)
            portico_ui_set_cursor_hint(ui, resize_cursor);
    }

    if (changed) {
        /* The caller already built the leading pane. Update its authored
         * extent for this solve when it was set directly from size. */
        portico_ui_node *pane = nullptr;
        for (portico_ui_node *child = hit->parent ? hit->parent->first_child : nullptr;
             child && child != hit; child = child->next_sibling)
            if (child->place == PORTICO_UI_PLACE_FLOW)
                pane = child;
        if (pane) {
            float *extent = side_by_side ? &pane->fixed_w : &pane->fixed_h;
            if (*extent == previous_size)
                *extent = *size;
        }
        ui->anim_pending = true;
    }
    return changed;
}
