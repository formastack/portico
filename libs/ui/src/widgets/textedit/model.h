#ifndef PORTICO_UI_TEXTEDIT_MODEL_H
#define PORTICO_UI_TEXTEDIT_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PORTICO_UI_TEXTEDIT_UNDO_MAX 32
#define PORTICO_UI_TEXTEDIT_UNDO_POOL_SIZE 4096

typedef struct portico_ui_undo_record {
    uint32_t pos;
    uint32_t del_len;
    uint32_t ins_len;
    uint32_t del_offset;
    uint32_t ins_offset;
    uint32_t cursor_before;
    uint32_t sel_before;
    uint32_t cursor_after;
    uint64_t timestamp_ms;
    bool can_coalesce;
} portico_ui_undo_record;

typedef struct portico_ui_undo_stack {
    portico_ui_undo_record records[PORTICO_UI_TEXTEDIT_UNDO_MAX];
    char pool[PORTICO_UI_TEXTEDIT_UNDO_POOL_SIZE];
    uint32_t pool_head;
    uint32_t count;
    uint32_t index;
} portico_ui_undo_stack;

/* Only the selection and history persist. Each frame borrows the caller's
 * UTF-8 buffer and supplies a timestamp for typing coalescence. */
typedef struct portico_ui_edit_model {
    uint32_t cursor;
    uint32_t sel_anchor;
    portico_ui_undo_stack undo;
} portico_ui_edit_model;

typedef struct portico_ui_edit_buffer {
    portico_ui_edit_model *model;
    char *bytes;
    size_t len, cap;
    uint64_t now_ms;
    bool password;
} portico_ui_edit_buffer;

static inline bool sel_active(const portico_ui_edit_model *ts) {
    return ts->sel_anchor != UINT32_MAX && ts->sel_anchor != ts->cursor;
}

static inline uint32_t sel_lo(const portico_ui_edit_model *ts) {
    return ts->sel_anchor < ts->cursor ? ts->sel_anchor : ts->cursor;
}

static inline uint32_t sel_hi(const portico_ui_edit_model *ts) {
    return ts->sel_anchor > ts->cursor ? ts->sel_anchor : ts->cursor;
}

static inline void sel_clear(portico_ui_edit_model *ts) {
    ts->sel_anchor = UINT32_MAX;
}

size_t portico_ui__edit_prev_char_boundary(const char *s, size_t pos);
size_t portico_ui__edit_next_char_boundary(const char *s, size_t len, size_t pos);
size_t portico_ui__edit_prev_word_boundary(const char *s, size_t pos);
size_t portico_ui__edit_next_word_end(const char *s, size_t len, size_t pos);
size_t portico_ui__edit_next_word_boundary(const char *s, size_t len, size_t pos);
void portico_ui__edit_word_boundaries_at(const char *s, size_t len, size_t pos, size_t *out_start,
                                         size_t *out_end);

[[nodiscard]] bool portico_ui__edit_insert(portico_ui_edit_buffer *edit, const char *text,
                                           size_t bytes, bool typing);
[[nodiscard]] bool portico_ui__edit_replace(portico_ui_edit_buffer *edit, size_t lo, size_t hi,
                                            const char *text);
[[nodiscard]] bool portico_ui__edit_delete(portico_ui_edit_buffer *edit, size_t lo, size_t hi);
[[nodiscard]] bool portico_ui__edit_undo(portico_ui_edit_buffer *edit);
[[nodiscard]] bool portico_ui__edit_redo(portico_ui_edit_buffer *edit);

#endif
