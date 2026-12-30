#ifndef PORTICO_UI_TEXTEDIT_H
#define PORTICO_UI_TEXTEDIT_H

#include "model.h"
#include <optics/text.h>
#include <portico/ui.h>

typedef enum portico_ui_edit_drag : uint8_t {
    PORTICO_UI_EDIT_IDLE,
    PORTICO_UI_EDIT_CHARACTER,
    PORTICO_UI_EDIT_WORD,
    PORTICO_UI_EDIT_LINE,
} portico_ui_edit_drag;

/* Retained by the node. Buffer and layout pointers stay frame-local. */
typedef struct portico_ui_textedit_state {
    portico_ui_edit_model model;
    /* Viewport scroll in content space (ADR-0185): the content offset that
     * keeps the caret inside the clipped viewport. Zero while unfocused. */
    float scroll_x;
    float scroll_y;
    portico_ui_edit_drag drag;
    bool select_all_seeded;
    /* Focus last frame: losing focus drops the selection (blur transition
     * only, so a selection set programmatically before focusing survives). */
    bool was_focused;
    bool was_password;
    uint64_t history_hash;

    uint64_t last_click_ms;
    float last_click_x;
    float last_click_y;
    int click_count;
    uint32_t sel_pivot_lo;
    uint32_t sel_pivot_hi;
} portico_ui_textedit_state;

typedef struct portico_ui_edit_layout {
    portico_ui_text_metrics metrics;
    float font_size, padding;
    float line_h, line_height;
    float glyph, pad_x, text_x0, right_inset;
    float basis_w, basis_h, view_w;
    optics_text_line *lines;
    uint32_t count, capacity;
    float width, height;
    bool dirty;
} portico_ui_edit_layout;

/* Borrowed for one call to portico_ui_textedit. */
typedef struct portico_ui_textedit_frame {
    portico_ui_node *node;
    const portico_ui_textedit_opts *opts;
    portico_ui_textedit_state *state;
    portico_ui_edit_buffer edit;
    portico_ui_response response;
    portico_ui_style_resolved style;
    uint32_t style_fields;
    bool disabled, error;
    portico_ui_edit_layout layout;
} portico_ui_textedit_frame;

/* A live IME owns the replacement range until it commits or cancels. */
static inline bool te_composing(const portico_ui_input *in,
                                const portico_ui_textedit_frame *frame) {
    return frame->response.focused && !frame->disabled && !frame->opts->password &&
           !frame->opts->readonly && frame->edit.bytes && frame->edit.cap > 1 &&
           (!in->ime_field_id || in->ime_field_id == frame->node->id) && in->preedit_utf8[0];
}

/* Both host offsets and byte columns copied from another line can land
 * inside a UTF-8 sequence. Snap to its start before the next edit. */
static inline uint32_t te_clamp_boundary(const char *buf, size_t len, size_t pos) {
    if (pos >= len)
        return (uint32_t)len;
    while (pos && ((unsigned char)buf[pos] & 0xc0) == 0x80)
        --pos;
    return (uint32_t)pos;
}

/* Index of the line that owns byte `pos` (the line before a hard break owns
 * the break byte, matching a caret placed just before Return). */
static inline uint32_t te_line_of_byte(const optics_text_line *lines, uint32_t count, size_t pos) {
    uint32_t i = 0;
    while (i + 1 < count && lines[i + 1].byte_start <= pos)
        i++;
    return i;
}

void portico_ui__textedit_measure(portico_ui *ui, portico_ui_textedit_frame *frame,
                                  optics_text_line *scratch, uint32_t capacity);
void portico_ui__textedit_sync_lines(portico_ui *ui, portico_ui_textedit_frame *frame);
uint32_t portico_ui__textedit_hit(portico_ui *ui, const portico_ui_textedit_frame *frame);
void portico_ui__textedit_input(portico_ui *ui, portico_ui_textedit_frame *frame);
void portico_ui__textedit_emit(portico_ui *ui, portico_ui_textedit_frame *frame);

#endif
