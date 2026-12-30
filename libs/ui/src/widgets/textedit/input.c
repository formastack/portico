/* Resolve pointer selection and keyboard input against the measured text. */
#include "../../input/input.h"
#include "../../internal.h"
#include "textedit.h"
#include <math.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
static inline uint64_t textedit_now_ms(void) {
    return (uint64_t)GetTickCount64();
}
#else
#include <time.h>
static inline uint64_t textedit_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}
#endif

/* Start / end byte of the visual line holding `pos`; with no line table
 * (single-line field) the line is the whole buffer. */
static size_t te_line_start(const optics_text_line *lines, uint32_t count, size_t pos) {
    return count ? lines[te_line_of_byte(lines, count, pos)].byte_start : 0;
}

static size_t te_line_end(const optics_text_line *lines, uint32_t count, size_t pos, size_t len) {
    return count ? lines[te_line_of_byte(lines, count, pos)].byte_end : len;
}

static void drag_unit(const portico_ui_textedit_frame *frame, uint32_t cursor, uint32_t *lo,
                      uint32_t *hi) {
    const portico_ui_edit_buffer *edit = &frame->edit;
    size_t start, end;
    if (frame->state->drag == PORTICO_UI_EDIT_WORD && !edit->password) {
        portico_ui__edit_word_boundaries_at(edit->bytes, edit->len, cursor, &start, &end);
    } else {
        const portico_ui_edit_layout *layout = &frame->layout;
        start = te_line_start(layout->lines, layout->count, cursor);
        end = te_line_end(layout->lines, layout->count, cursor, edit->len);
    }
    *lo = (uint32_t)start;
    *hi = (uint32_t)end;
}

static void pointer_press(portico_ui *ui, portico_ui_textedit_frame *frame) {
    portico_ui_textedit_state *ts = frame->state;
    portico_ui_edit_model *model = &ts->model;
    uint64_t now_ms = textedit_now_ms();
    float click_x = ui->input.cursor.x;
    float click_y = ui->input.cursor.y;
    bool is_multiclick =
        (ts->last_click_ms > 0 && now_ms >= ts->last_click_ms &&
         now_ms - ts->last_click_ms <= 400 && fabsf(click_x - ts->last_click_x) <= 5.0f &&
         fabsf(click_y - ts->last_click_y) <= 5.0f);
    if (is_multiclick) {
        ts->click_count = (ts->click_count % 3) + 1;
    } else {
        ts->click_count = 1;
    }
    ts->last_click_ms = now_ms;
    ts->last_click_x = click_x;
    ts->last_click_y = click_y;

    if (ts->click_count == 1 && frame->opts->select_all_on_focus && !ts->select_all_seeded &&
        frame->edit.len > 0) {
        model->sel_anchor = 0;
        model->cursor = (uint32_t)frame->edit.len;
        ts->select_all_seeded = true;
        ts->drag = PORTICO_UI_EDIT_IDLE;
        return;
    }
    uint32_t cursor = portico_ui__textedit_hit(ui, frame);
    if (ts->click_count > 1) {
        ts->drag = ts->click_count == 2 ? PORTICO_UI_EDIT_WORD : PORTICO_UI_EDIT_LINE;
        drag_unit(frame, cursor, &ts->sel_pivot_lo, &ts->sel_pivot_hi);
        model->sel_anchor = ts->sel_pivot_lo;
        model->cursor = ts->sel_pivot_hi;
    } else if (ui->input.mods & PORTICO_UI_MOD_SHIFT) {
        if (model->sel_anchor == UINT32_MAX)
            model->sel_anchor = model->cursor;
        model->cursor = cursor;
        if (ts->drag != PORTICO_UI_EDIT_IDLE)
            ts->drag = PORTICO_UI_EDIT_CHARACTER;
    } else {
        model->cursor = cursor;
        model->sel_anchor = cursor;
        ts->drag = PORTICO_UI_EDIT_CHARACTER;
    }
}

static void pointer_input(portico_ui *ui, portico_ui_textedit_frame *frame) {
    portico_ui_textedit_state *ts = frame->state;
    portico_ui_edit_model *model = &ts->model;
    if (frame->response.pressed && ui->input.mouse_pressed[PORTICO_UI_MOUSE_LEFT]) {
        pointer_press(ui, frame);
        return;
    }
    if (ts->drag == PORTICO_UI_EDIT_IDLE)
        return;
    if (!ui->input.mouse_down[PORTICO_UI_MOUSE_LEFT]) {
        ts->drag = PORTICO_UI_EDIT_IDLE;
        if (model->sel_anchor == model->cursor)
            sel_clear(model);
        return;
    }
    uint32_t cursor = portico_ui__textedit_hit(ui, frame);
    if (ts->drag == PORTICO_UI_EDIT_CHARACTER) {
        model->cursor = cursor;
        return;
    }
    uint32_t lo, hi;
    drag_unit(frame, cursor, &lo, &hi);
    if (cursor < ts->sel_pivot_lo) {
        model->sel_anchor = ts->sel_pivot_hi;
        model->cursor = lo;
    } else if (cursor > ts->sel_pivot_hi) {
        model->sel_anchor = ts->sel_pivot_lo;
        model->cursor = hi;
    } else {
        model->sel_anchor = ts->sel_pivot_lo;
        model->cursor = ts->sel_pivot_hi;
    }
}

static void focus_selection(const portico_ui *ui, portico_ui_textedit_frame *frame) {
    portico_ui_textedit_state *ts = frame->state;
    const portico_ui_response *r = &frame->response;
    const size_t len = frame->edit.len;
    /* An empty field consumes the focus event too. Otherwise the next
     * frame would select and replace the user's first typed character. */
    if (r->focused && frame->opts->select_all_on_focus && !ts->select_all_seeded) {
        if (len > 0 && !ui->input.mouse_pressed[PORTICO_UI_MOUSE_LEFT]) {
            ts->model.sel_anchor = 0;
            ts->model.cursor = (uint32_t)len;
        }
        ts->select_all_seeded = true;
    }
    if (!r->focused) {
        /* Blur by clicking elsewhere; a press on this field itself is not
         * one (its own click logic owns the selection). */
        if (ts->was_focused && !r->pressed)
            sel_clear(&ts->model);
        ts->select_all_seeded = false;
        ts->drag = PORTICO_UI_EDIT_IDLE;
        ts->click_count = 0;
    }
    ts->was_focused = r->focused;
}

static bool ime_input(const portico_ui_input *input, portico_ui_edit_buffer *edit) {
    bool changed = false;
    /* Keep deletion and replacement in one undo record. A replacement
     * that exceeds capacity must leave both the bytes and caret intact. */
    if (!edit->password && (input->ime_delete_before || input->ime_delete_after)) {
        const size_t cursor = edit->model->cursor;
        size_t lo = cursor >= input->ime_delete_before ? cursor - input->ime_delete_before : 0;
        size_t hi = input->ime_delete_after > edit->len - cursor ? edit->len
                                                                 : cursor + input->ime_delete_after;
        lo = te_clamp_boundary(edit->bytes, edit->len, lo);
        while (hi < edit->len && ((unsigned char)edit->bytes[hi] & 0xc0) == 0x80)
            ++hi;
        if (hi > lo) {
            if (!portico_ui__edit_replace(edit, lo, hi, input->text_utf8))
                return false;
            changed = true;
        }
    }
    if (!changed && input->text_utf8[0]) {
        if (!portico_ui__edit_insert(edit, input->text_utf8, strlen(input->text_utf8), true))
            return false;
        changed = true;
    }
    if (input->ime_selection && !edit->password) {
        portico_ui_edit_model *model = edit->model;
        model->cursor = te_clamp_boundary(edit->bytes, edit->len, input->ime_cursor);
        model->sel_anchor = te_clamp_boundary(edit->bytes, edit->len, input->ime_anchor);
        if (model->cursor == model->sel_anchor)
            sel_clear(model);
    }
    return changed;
}

static void record_change(portico_ui_textedit_frame *frame, bool changed) {
    if (!changed)
        return;
    frame->response.changed = true;
    frame->layout.dirty = frame->opts->multiline;
}

static void move_caret(portico_ui_edit_model *model, size_t byte, bool extend) {
    if (!extend)
        sel_clear(model);
    else if (model->sel_anchor == UINT32_MAX)
        model->sel_anchor = model->cursor;
    model->cursor = (uint32_t)byte;
}

/* Arrow and deletion keys share character, word and line destinations. */
typedef enum edit_step : uint8_t {
    STEP_CHARACTER,
    STEP_WORD_START,
    STEP_WORD_END,
    STEP_LINE,
} edit_step;

static size_t horizontal_target(const portico_ui_textedit_frame *frame, bool forward,
                                edit_step step) {
    const portico_ui_edit_buffer *edit = &frame->edit;
    const size_t cursor = edit->model->cursor;
    const portico_ui_edit_layout *layout = &frame->layout;
    if (step == STEP_LINE || (edit->password && step != STEP_CHARACTER))
        return forward ? te_line_end(layout->lines, layout->count, cursor, edit->len)
                       : te_line_start(layout->lines, layout->count, cursor);
    if (step == STEP_CHARACTER)
        return forward ? portico_ui__edit_next_char_boundary(edit->bytes, edit->len, cursor)
                       : portico_ui__edit_prev_char_boundary(edit->bytes, cursor);
    if (!forward)
        return portico_ui__edit_prev_word_boundary(edit->bytes, cursor);
    return step == STEP_WORD_END
               ? portico_ui__edit_next_word_end(edit->bytes, edit->len, cursor)
               : portico_ui__edit_next_word_boundary(edit->bytes, edit->len, cursor);
}

static size_t vertical_target(const portico_ui_textedit_frame *frame, bool down, bool document) {
    const portico_ui_edit_layout *layout = &frame->layout;
    const size_t cursor = frame->edit.model->cursor;
    const uint32_t index = te_line_of_byte(layout->lines, layout->count, cursor);
    if (document || !layout->count || (down ? index + 1 >= layout->count : index == 0))
        return down ? frame->edit.len : 0;
    const size_t col = cursor - layout->lines[index].byte_start;
    const optics_text_line *next = &layout->lines[down ? index + 1 : index - 1];
    const size_t length = next->byte_end - next->byte_start;
    const size_t target = next->byte_start + (col < length ? col : length);
    return te_clamp_boundary(frame->edit.bytes, frame->edit.len, target);
}

static void keyboard_input(portico_ui *ui, portico_ui_textedit_frame *frame) {
    portico_ui_edit_buffer *edit = &frame->edit;
    portico_ui_edit_model *ts = edit->model;
    const char *buf = edit->bytes;
    const bool multiline = frame->opts->multiline;
    portico_ui_response *r = &frame->response;
    /* Keyboard events. The bindings follow the context's key convention
     * (ADR-0202): `cmd` is the shortcut modifier (Ctrl on PC, Cmd on Mac),
     * `word` acts on words (Ctrl on PC, Option on Mac), and `line` is the
     * Mac's Cmd+arrow / Cmd+Backspace reach to the line or document end. */
    const uint32_t mods = ui->input.mods;
    const bool mac = ui->key_convention == PORTICO_UI_KEYS_MAC;
    const bool shift = (mods & PORTICO_UI_MOD_SHIFT) != 0;
    const bool cmd = (mods & (mac ? PORTICO_UI_MOD_SUPER : PORTICO_UI_MOD_CTRL)) != 0;
    const bool word = (mods & (mac ? PORTICO_UI_MOD_ALT : PORTICO_UI_MOD_CTRL)) != 0;
    const bool line = mac && cmd;
    const edit_step step = line    ? STEP_LINE
                           : !word ? STEP_CHARACTER
                           : mac   ? STEP_WORD_END
                                   : STEP_WORD_START;
    for (uint32_t i = 0; i < ui->input.key_count; i++) {
        portico_ui_key_event k = ui->input.keys[i];
        if (!k.pressed)
            continue;

        const size_t len = edit->len;
        if (k.key == PORTICO_UI_KEY_TAB && frame->opts->accept_tab) {
            r->tabbed = true;
            portico_ui_consume_key(ui, PORTICO_UI_KEY_TAB);
        } else if (k.key == PORTICO_UI_KEY_LEFT || k.key == PORTICO_UI_KEY_RIGHT) {
            if (line)
                portico_ui__textedit_sync_lines(ui, frame);
            const bool forward = k.key == PORTICO_UI_KEY_RIGHT;
            const size_t dest = !line && !shift && sel_active(ts)
                                    ? (forward ? sel_hi(ts) : sel_lo(ts))
                                    : horizontal_target(frame, forward, step);
            move_caret(ts, dest, shift);
        } else if (multiline && (k.key == PORTICO_UI_KEY_UP || k.key == PORTICO_UI_KEY_DOWN)) {
            portico_ui__textedit_sync_lines(ui, frame);
            move_caret(ts, vertical_target(frame, k.key == PORTICO_UI_KEY_DOWN, line), shift);
        } else if (k.key == PORTICO_UI_KEY_HOME || k.key == PORTICO_UI_KEY_END) {
            portico_ui__textedit_sync_lines(ui, frame);
            const bool end = k.key == PORTICO_UI_KEY_END;
            const size_t dest =
                multiline && !cmd ? horizontal_target(frame, end, STEP_LINE) : (end ? len : 0);
            move_caret(ts, dest, shift);
        } else if (k.key == PORTICO_UI_KEY_BACKSPACE || k.key == PORTICO_UI_KEY_DELETE) {
            const bool forward = k.key == PORTICO_UI_KEY_DELETE;
            if (sel_active(ts)) {
                record_change(frame, portico_ui__edit_delete(edit, sel_lo(ts), sel_hi(ts)));
            } else if (forward ? ts->cursor < len : ts->cursor > 0) {
                if (line)
                    portico_ui__textedit_sync_lines(ui, frame);
                const size_t dest = horizontal_target(frame, forward, step);
                const size_t lo = forward ? ts->cursor : dest;
                const size_t hi = forward ? dest : ts->cursor;
                record_change(frame, portico_ui__edit_delete(edit, lo, hi));
            }
        } else if (k.key == PORTICO_UI_KEY_RETURN) {
            if (multiline) {
                record_change(frame, portico_ui__edit_insert(edit, "\n", 1, false));
            } else {
                r->submitted = true;
                portico_ui_consume_key(ui, PORTICO_UI_KEY_RETURN);
            }
        } else if (cmd && (k.key == 'a' || k.key == 'A')) {
            ts->sel_anchor = 0;
            ts->cursor = (uint32_t)len;
        } else if (!edit->password && cmd && (k.key == 'c' || k.key == 'C')) {
            if (sel_active(ts)) {
                uint32_t lo = sel_lo(ts), hi = sel_hi(ts);
                portico_ui_copy(ui, &(portico_ui_copy_opts){.utf8 = buf + lo, .len = hi - lo});
            }
        } else if (!edit->password && cmd && (k.key == 'x' || k.key == 'X')) {
            if (sel_active(ts)) {
                uint32_t lo = sel_lo(ts), hi = sel_hi(ts);
                portico_ui_copy(ui, &(portico_ui_copy_opts){.utf8 = buf + lo, .len = hi - lo});
                record_change(frame, portico_ui__edit_delete(edit, lo, hi));
            }
        } else if (cmd && (k.key == 'v' || k.key == 'V')) {
            portico_ui_request_paste(ui);
        } else if (cmd && (k.key == 'z' || k.key == 'Z')) {
            record_change(frame, shift ? portico_ui__edit_redo(edit) : portico_ui__edit_undo(edit));
            portico_ui_consume_key(ui, k.key);
        } else if (cmd && !mac && (k.key == 'y' || k.key == 'Y')) {
            record_change(frame, portico_ui__edit_redo(edit));
            portico_ui_consume_key(ui, k.key);
        }
    }
}

void portico_ui__textedit_input(portico_ui *ui, portico_ui_textedit_frame *frame) {
    portico_ui_edit_buffer *edit = &frame->edit;
    bool editable = !frame->disabled && edit->bytes && edit->cap > 1 && !frame->opts->readonly;
    /* A pointer coordinate in the preview cannot index the committed buffer. */
    if (te_composing(&ui->input, frame))
        frame->state->drag = PORTICO_UI_EDIT_IDLE;
    else if (editable)
        pointer_input(ui, frame);
    focus_selection(ui, frame);
    frame->response.changed = false;
    frame->response.tabbed = false;
    frame->response.submitted = false;
    if (!editable || !frame->response.focused)
        return;
    edit->now_ms = textedit_now_ms();
    if (!ui->input.ime_field_id || ui->input.ime_field_id == frame->node->id) {
        record_change(frame, ime_input(&ui->input, edit));
        /* A soft keyboard can also send scoped Backspace and Enter. */
        keyboard_input(ui, frame);
    }
    uint32_t paste_len = 0;
    const char *paste = portico_ui__take_paste(ui, &paste_len);
    if (paste && paste_len) {
        record_change(frame, portico_ui__edit_insert(edit, paste, paste_len, false));
        if (edit->password)
            memset(ui->paste_buf, 0, paste_len);
    }
}
