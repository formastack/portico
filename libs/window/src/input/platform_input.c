/* Pre-fold events shared by the native window backends (ADR-0107). */
#include "input/platform_input.h"
#include "input/event_internal.h"
#include "input/platform_text.h"

#include <string.h>

void portico_window_emit_pointer_with_kind(portico_window_accum *acc,
                                           portico_window_event_type type, double x, double y,
                                           portico_window_pointer_kind kind) {
    portico_window_event ev = {.type = type, .pointer = {.x = (float)x, .y = (float)y}};
    if (!portico_window__event_seam_emit(&ev))
        return;
    acc->cx = ev.pointer.x;
    acc->cy = ev.pointer.y;
    acc->pointer_kind = kind;
}

void portico_window_emit_pointer(portico_window_accum *acc, portico_window_event_type type,
                                 double x, double y) {
    portico_window_emit_pointer_with_kind(acc, type, x, y, PORTICO_WINDOW_POINTER_MOUSE);
}

void portico_window_emit_button_with_kind(portico_window_accum *acc,
                                          portico_window_event_button button,
                                          portico_window_pointer_kind kind) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_POINTER_BUTTON, .button = button};
    if (!portico_window__event_seam_emit(&ev))
        return;
    int i = ev.button.button;
    if (i < 0 || i >= PORTICO_WINDOW_BUTTON_COUNT)
        return;
    acc->cx = ev.button.x;
    acc->cy = ev.button.y;
    acc->pointer_kind = kind;
    bool d = ev.button.pressed;
    if (d && !acc->down[i])
        acc->pressed[i] = true;
    if (!d && acc->down[i])
        acc->released[i] = true;
    acc->down[i] = d;
}

void portico_window_emit_button(portico_window_accum *acc, portico_window_event_button button) {
    portico_window_emit_button_with_kind(acc, button, PORTICO_WINDOW_POINTER_MOUSE);
}

void portico_window_emit_scroll(portico_window_accum *acc, double dx, double dy, bool continuous) {
    portico_window_event ev = {
        .type = PORTICO_WINDOW_EVENT_SCROLL,
        .scroll = {.dx = (float)dx, .dy = (float)dy, .continuous = continuous}};
    if (!portico_window__event_seam_emit(&ev))
        return;
    if (ev.scroll.dx != 0.0f)
        portico_window_scroll_accum_delta(&acc->scroll_y, &acc->scroll_px_y, &acc->scroll_x,
                                          &acc->scroll_px_x, 1, (double)ev.scroll.dx,
                                          ev.scroll.continuous);
    if (ev.scroll.dy != 0.0f)
        portico_window_scroll_accum_delta(&acc->scroll_y, &acc->scroll_px_y, &acc->scroll_x,
                                          &acc->scroll_px_x, 0, (double)ev.scroll.dy,
                                          ev.scroll.continuous);
}

void portico_window_emit_pointer_delta(double dx, double dy) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_POINTER_DELTA,
                               .pointer_delta = {.dx = (float)dx, .dy = (float)dy}};
    (void)portico_window__event_seam_emit(&ev);
}

void portico_window_emit_key_physical(portico_window_accum *acc, int key,
                                      portico_window_scancode scancode, bool pressed, bool repeat) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_KEY,
                               .keyboard = {.key = key,
                                            .scancode = scancode,
                                            .pressed = pressed,
                                            .repeat = repeat,
                                            .mods = acc->mods}};
    if (!portico_window__event_seam_emit(&ev))
        return;
    if (ev.keyboard.key != 0)
        portico_window_fold_key(acc->keys, &acc->key_count, &acc->key_state, ev.keyboard);
}

void portico_window_emit_key(portico_window_accum *acc, int key, bool pressed, bool repeat) {
    portico_window_emit_key_physical(acc, key, PORTICO_WINDOW_SCANCODE_NONE, pressed, repeat);
}

void portico_window_emit_modifiers(portico_window_accum *acc, uint32_t mods) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_MODIFIERS, .modifiers = {.mods = mods}};
    if (!portico_window__event_seam_emit(&ev))
        return;
    acc->level_changed |= acc->mods != ev.modifiers.mods;
    acc->mods = ev.modifiers.mods;
}

void portico_window_emit_text_cp(portico_window_accum *acc, uint32_t cp) {
    char bytes[5];
    const size_t n = portico_window_encode_text_cp(cp, bytes);
    if (n) {
        bytes[n] = '\0';
        portico_window_emit_text(acc, bytes, n);
    }
}

void portico_window_emit_text(portico_window_accum *acc, const char *utf8, size_t n) {
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_TEXT_COMMIT,
                               .text = {.utf8 = utf8, .len = n}};
    if (!portico_window__event_seam_emit(&ev))
        return;
    if (ev.text.utf8 && ev.text.len)
        portico_window_utf8_append(acc->text, sizeof acc->text, ev.text.utf8, ev.text.len);
}

portico_window_event_preedit portico_window_fold_preedit(char dst[PORTICO_WINDOW_PREEDIT_MAX],
                                                         portico_window_event_preedit input) {
    dst[0] = '\0';
    const size_t len = input.utf8 ? portico_window_utf8_append(dst, PORTICO_WINDOW_PREEDIT_MAX,
                                                               input.utf8, input.len)
                                  : 0;
    return (portico_window_event_preedit){
        .utf8 = dst,
        .len = len,
        .cursor = (uint32_t)portico_window_utf8_floor_boundary(dst, len, input.cursor),
        .sel_lo = (uint32_t)portico_window_utf8_floor_boundary(dst, len, input.sel_lo),
        .sel_hi = (uint32_t)portico_window_utf8_floor_boundary(dst, len, input.sel_hi),
    };
}

void portico_window_emit_preedit(portico_window_accum *acc, portico_window_event_preedit preedit) {
    preedit.len = preedit.utf8 ? strlen(preedit.utf8) : 0;
    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_PREEDIT, .preedit = preedit};
    if (!portico_window__event_seam_emit(&ev))
        return;
    acc->level_changed = true;
    preedit = portico_window_fold_preedit(acc->preedit, ev.preedit);
    acc->preedit_cursor = preedit.cursor;
    acc->preedit_sel_lo = preedit.sel_lo;
    acc->preedit_sel_hi = preedit.sel_hi;
}

/* Copy this frame's edges and retain held state and the IME composition
 * for subsequent frames. Backends append protocol-specific data afterwards. */
void portico_window_input_drain(portico_window_accum *acc, portico_window_input *in,
                                portico_window_point display_size, float dt) {
    memset(in, 0, sizeof *in);
    in->cursor = (portico_window_point){(float)acc->cx, (float)acc->cy};
    in->pointer_kind = acc->pointer_kind;
    in->display_size = display_size;
    in->dt_seconds = dt;
    in->mods = acc->mods;
    in->scroll_x = (float)acc->scroll_x;
    in->scroll_y = (float)acc->scroll_y;
    in->scroll_pixels_x = (float)acc->scroll_px_x;
    in->scroll_pixels_y = (float)acc->scroll_px_y;
    for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; i++) {
        in->mouse_down[i] = acc->down[i];
        in->mouse_pressed[i] = acc->pressed[i];
        in->mouse_released[i] = acc->released[i];
    }
    memcpy(in->text_utf8, acc->text, sizeof in->text_utf8);
    memcpy(in->preedit_utf8, acc->preedit, sizeof in->preedit_utf8);
    in->preedit_cursor = acc->preedit_cursor;
    in->preedit_sel_lo = acc->preedit_sel_lo;
    in->preedit_sel_hi = acc->preedit_sel_hi;
    acc->level_changed = false;
    in->key_state = acc->key_state;
    acc->key_state.overflowed = false;
    in->key_count = acc->key_count;
    for (uint32_t i = 0; i < acc->key_count; i++)
        in->keys[i] = acc->keys[i];
    /* clear per-frame edges; keep level state (down/cursor/mods/preedit) */
    for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; i++)
        acc->pressed[i] = acc->released[i] = false;
    /* Touch contacts do not hover after release: once the release edge has
     * been delivered to resolve click activation, park the synthetic pointer
     * off-screen so the next frame has no residual hover state (ADR-0230). */
    if (acc->pointer_kind == PORTICO_WINDOW_POINTER_TOUCH &&
        !acc->down[PORTICO_WINDOW_BUTTON_LEFT]) {
        acc->cx = -1e9;
        acc->cy = -1e9;
    }
    acc->scroll_x = acc->scroll_y = 0.0;
    acc->scroll_px_x = acc->scroll_px_y = 0.0;
    acc->key_count = 0;
    acc->text[0] = '\0';
}

bool portico_window_input_discrete(const portico_window_accum *acc) {
    if (acc->key_count != 0 || acc->text[0] != '\0' || acc->level_changed || acc->scroll_x != 0.0 ||
        acc->scroll_y != 0.0 || acc->scroll_px_x != 0.0 || acc->scroll_px_y != 0.0)
        return true;
    for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; i++) {
        if (acc->pressed[i] || acc->released[i])
            return true;
    }
    return false;
}

bool portico_window_input_changed(const portico_window_accum *acc, double *pcx, double *pcy) {
    bool moved = (acc->cx != *pcx) || (acc->cy != *pcy);
    *pcx = acc->cx;
    *pcy = acc->cy;
    return moved || portico_window_input_discrete(acc);
}

bool portico_window_input_held(const portico_window_accum *acc) {
    for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; i++)
        if (acc->down[i])
            return true;
    return false;
}
