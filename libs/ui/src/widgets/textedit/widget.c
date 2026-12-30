/* Single-line and multi-line editors share the same widget (ADR-0082). */
#include "../../input/input.h"
#include "../../internal.h"
#include "../../style/style.h"
#include "../../text/seam.h"
#include "textedit.h"
#include <string.h>

#define PORTICO_UI_TEXTEDIT_LINE_HEIGHT 1.4f

portico_ui_response portico_ui_textedit(portico_ui *ui, const portico_ui_textedit_opts *opts) {
    portico_ui_textedit_opts default_opts = {};
    if (!opts)
        opts = &default_opts;
    if (opts->password && opts->multiline) {
        default_opts = *opts;
        default_opts.multiline = false;
        opts = &default_opts;
    }

    portico_ui__apply_box(ui, opts->box);
    const portico_ui_theme *t = &ui->theme;
    bool disabled = ui->next_disabled;
    for (portico_ui_node *parent = portico_ui__open_container(ui); parent; parent = parent->parent)
        disabled = disabled || parent->box_disabled;
    bool error = ui->next_error || opts->box.error;
    ui->next_disabled = false;
    ui->next_error = false;
    ui->next_placeholder = nullptr;
    portico_ui_style eff = portico_ui__style_effective(ui);
    float font_size = portico_ui__style_font_size(ui, &eff, t);
    float padding = portico_ui__style_padding(&eff, t);

    portico_ui_id id = portico_ui__gen_id(ui, opts->box.id, nullptr, "textedit");
    portico_ui_node *n = portico_ui__store_touch(ui, id);
    if (!n)
        return (portico_ui_response){};
    portico_ui__link_child(ui, n);
    portico_ui__node_box(ui, n, &opts->box);
    n->is_container = false;

    char *buf = opts->cap ? opts->buf : nullptr;
    size_t buf_cap = opts->cap;
    bool multiline = opts->multiline;

    portico_ui_textedit_state *ts = portico_ui_node_state(n, sizeof *ts, nullptr);
    if (!ts)
        return (portico_ui_response){};

    if (buf && buf_cap > 0)
        buf[buf_cap - 1] = '\0';
    size_t len = buf ? strlen(buf) : 0;
    ts->model.cursor = te_clamp_boundary(buf, len, ts->model.cursor);
    if (ts->model.sel_anchor != UINT32_MAX)
        ts->model.sel_anchor = te_clamp_boundary(buf, len, ts->model.sel_anchor);
    ts->sel_pivot_lo = te_clamp_boundary(buf, len, ts->sel_pivot_lo);
    ts->sel_pivot_hi = te_clamp_boundary(buf, len, ts->sel_pivot_hi);
    /* History offsets belong to the last edited value. A host can replace
     * the bytes in place, including with different UTF-8 boundaries. */
    if (opts->password) {
        if (!ts->was_password)
            memset(&ts->model.undo, 0, sizeof ts->model.undo);
        ts->history_hash = 0;
    } else if (ts->model.undo.count && ts->history_hash != portico_ui__hash(buf, len, 0)) {
        memset(&ts->model.undo, 0, sizeof ts->model.undo);
    }
    ts->was_password = opts->password;

    portico_ui_text_metrics fm = portico_ui__text_measure(ui, "Ag", font_size, 0.0f);
    float line_h = fm.height > 0.0f ? fm.height : font_size;
    float line_height = line_h * PORTICO_UI_TEXTEDIT_LINE_HEIGHT;

    portico_ui_response r = portico_ui__interact(ui, n, true, true, disabled);

    /* Text cursor hint on hover or drag */
    if (!disabled) {
        portico_ui__node_set_cursor(n, PORTICO_UI_CURSOR_TEXT);
        if (ts->drag != PORTICO_UI_EDIT_IDLE)
            portico_ui_set_cursor_hint(ui, PORTICO_UI_CURSOR_TEXT);
    }

    portico_ui_style_resolved rs = portico_ui__style_resolve(ui, &eff, t, r.state);

    portico_ui_textedit_frame frame = {
        .node = n,
        .opts = opts,
        .state = ts,
        .edit = {.model = &ts->model,
                 .bytes = buf,
                 .len = len,
                 .cap = buf_cap,
                 .password = opts->password},
        .response = r,
        .style = rs,
        .style_fields = eff.fields,
        .disabled = disabled,
        .error = error,
        .layout = {.metrics = fm,
                   .font_size = font_size,
                   .padding = padding,
                   .line_h = line_h,
                   .line_height = line_height},
    };
    optics_text_line scratch[32];
    portico_ui__textedit_measure(ui, &frame, scratch, sizeof scratch / sizeof *scratch);
    portico_ui__textedit_input(ui, &frame);
    if (frame.response.changed && ts->model.undo.count)
        ts->history_hash = portico_ui__hash(buf, frame.edit.len, 0);
    portico_ui__textedit_emit(ui, &frame);
    r = frame.response;

    uint32_t sem_flags = (r.focused ? PORTICO_UI_A11Y_FOCUSED : 0) |
                         (disabled ? PORTICO_UI_A11Y_DISABLED : 0) |
                         (opts->readonly ? PORTICO_UI_A11Y_READONLY : 0);
    portico_ui__node_semantics(ui, n,
                               multiline ? PORTICO_UI_ROLE_TEXTAREA : PORTICO_UI_ROLE_TEXTFIELD,
                               opts->box.id, opts->password ? nullptr : buf, sem_flags);

    if (r.submitted) {
        portico_ui__feedback_replace(ui, n->id, PORTICO_UI_FEEDBACK_CLICK,
                                     PORTICO_UI_FEEDBACK_SUBMIT);
    } else if (r.clicked && !ui->input.mouse_released[PORTICO_UI_MOUSE_LEFT]) {
        /* Space / Return inside a text editor is text input, never a button click. */
        portico_ui__feedback_drop(ui, n->id, PORTICO_UI_FEEDBACK_CLICK);
    }
    ui->last_response = r;
    return r;
}

void portico_ui__text_scroll_resolve(portico_ui *ui) {
    if (!ui || !ui->text_scroll.node)
        return;
    const optics_gfx_rect solved = ui->text_scroll.node->final_rect;
    if (fabsf(solved.w - ui->text_scroll.w) > 0.5f || fabsf(solved.h - ui->text_scroll.h) > 0.5f)
        ui->anim_pending = true;
}

void portico_ui_textedit_set_caret(portico_ui *ui, const portico_ui_textedit_set_caret_opts *opts) {
    if (!ui || !opts || !opts->label)
        return;
    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, opts->label));
    if (!n)
        return;
    portico_ui_textedit_state *ts = portico_ui_node_state(n, sizeof *ts, nullptr);
    if (ts) {
        ts->model.cursor = opts->caret;
        sel_clear(&ts->model);
    }
}

bool portico_ui_textedit_get_caret(const portico_ui *ui,
                                   const portico_ui_textedit_get_caret_opts *opts) {
    if (!ui || !opts || !opts->label)
        return false;
    portico_ui_node *n = portico_ui_find((portico_ui *)ui, portico_ui_current_id(ui, opts->label));
    if (!n)
        return false;
    portico_ui_textedit_state *ts = portico_ui_node_state(n, sizeof *ts, nullptr);
    if (!ts)
        return false;
    if (opts->out_caret)
        *opts->out_caret = ts->model.cursor;
    return true;
}

void portico_ui_textedit_set_selection(portico_ui *ui,
                                       const portico_ui_textedit_set_selection_opts *opts) {
    if (!ui || !opts || !opts->label)
        return;
    portico_ui_node *n = portico_ui_find(ui, portico_ui_current_id(ui, opts->label));
    if (!n)
        return;
    portico_ui_textedit_state *ts = portico_ui_node_state(n, sizeof *ts, nullptr);
    if (ts) {
        ts->model.sel_anchor = opts->sel_start;
        ts->model.cursor = opts->sel_end;
    }
}

bool portico_ui_textedit_get_selection(const portico_ui *ui,
                                       const portico_ui_textedit_get_selection_opts *opts) {
    if (!ui || !opts || !opts->label)
        return false;
    portico_ui_node *n = portico_ui_find((portico_ui *)ui, portico_ui_current_id(ui, opts->label));
    if (!n)
        return false;
    portico_ui_textedit_state *ts = portico_ui_node_state(n, sizeof *ts, nullptr);
    if (!ts || !sel_active(&ts->model))
        return false;
    if (opts->out_sel_start)
        *opts->out_sel_start = sel_lo(&ts->model);
    if (opts->out_sel_end)
        *opts->out_sel_end = sel_hi(&ts->model);
    return true;
}
