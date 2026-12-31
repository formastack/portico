/* Contact lifetime is keyed by ID, independent of the order in which
 * Android enumerates the current pointers in each motion event. */
#ifndef PORTICO_WINDOW_ANDROID_TOUCH_H
#define PORTICO_WINDOW_ANDROID_TOUCH_H

#include "input/event_internal.h"
#include "input/platform_input.h"

typedef struct android_contacts {
    portico_window_event_touch points[32];
    size_t count;
    bool emulate;
} android_contacts;

/* Losing focus can interrupt a batch before the UI sees its edges. Cancel
 * captures off-screen, including a queued UP, without replaying that batch
 * on resume. A second cancellation must preserve the pending release. */
static inline void android_discard_input(portico_window_accum *acc) {
    portico_window_accum cleared = {
        .cx = -1e9, .cy = -1e9, .pointer_kind = PORTICO_WINDOW_POINTER_TOUCH};
    for (int i = 0; i < PORTICO_WINDOW_BUTTON_COUNT; ++i)
        cleared.released[i] = acc->down[i] || acc->released[i];
    *acc = cleared;
}

static inline bool android_input_gesture(const portico_window_input *in) {
    /* Back navigation can synthesize Escape. Never open clipboard access for it. */
    for (uint32_t i = 0; i < in->key_count; ++i)
        if (in->keys[i].pressed && !in->keys[i].repeat &&
            in->keys[i].key != PORTICO_WINDOW_KEY_ESCAPE)
            return true;
    return in->cursor.x >= 0 && in->cursor.x < in->display_size.x && in->cursor.y >= 0 &&
           in->cursor.y < in->display_size.y &&
           (in->mouse_pressed[PORTICO_WINDOW_BUTTON_LEFT] ||
            in->mouse_released[PORTICO_WINDOW_BUTTON_LEFT]);
}

static inline void android_touch_with_kind(android_contacts *contacts, portico_window_accum *acc,
                                           portico_window_event_touch point,
                                           portico_window_pointer_kind kind) {
    const bool down = point.phase == PORTICO_WINDOW_TOUCH_DOWN;
    const bool move = point.phase == PORTICO_WINDOW_TOUCH_MOVE;
    size_t i = 0;
    while (i < contacts->count && contacts->points[i].id != point.id)
        ++i;
    if (down) {
        if (i != contacts->count || i == sizeof contacts->points / sizeof contacts->points[0])
            return;
        ++contacts->count;
    } else {
        if (i == contacts->count)
            return;
        point.primary = contacts->points[i].primary;
    }
    if (down || move)
        contacts->points[i] = point;
    else
        contacts->points[i] = contacts->points[--contacts->count];

    portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_TOUCH, .touch = point};
    const bool pass = portico_window__event_seam_emit(&ev);
    if (!point.primary)
        return;
    if (down)
        contacts->emulate = pass;
    if (!contacts->emulate)
        return;
    if (move) {
        if (pass) {
            portico_window_emit_pointer_with_kind(acc, PORTICO_WINDOW_EVENT_POINTER_MOVE,
                                                  ev.touch.x, ev.touch.y, kind);
        }
        return;
    }
    /* A dropped UP must not leave the UI's pointer captured. */
    const bool cancel = !pass || point.phase == PORTICO_WINDOW_TOUCH_CANCEL;
    portico_window_emit_button_with_kind(acc,
                                         (portico_window_event_button){
                                             .x = cancel ? -1e9f : ev.touch.x,
                                             .y = cancel ? -1e9f : ev.touch.y,
                                             .button = PORTICO_WINDOW_BUTTON_LEFT,
                                             .pressed = down,
                                         },
                                         kind);
    if (cancel || (!down && acc->down[PORTICO_WINDOW_BUTTON_LEFT])) {
        /* A filtered synthetic UP must end capture just like CANCEL.
         * Release off-screen so it cannot activate a widget. */
        acc->cx = acc->cy = -1e9;
        acc->pointer_kind = kind;
        acc->released[PORTICO_WINDOW_BUTTON_LEFT] |= acc->down[PORTICO_WINDOW_BUTTON_LEFT];
        acc->down[PORTICO_WINDOW_BUTTON_LEFT] = false;
        acc->pressed[PORTICO_WINDOW_BUTTON_LEFT] = false;
    }
    if (!down)
        contacts->emulate = false;
}

static inline void android_touch(android_contacts *contacts, portico_window_accum *acc,
                                 portico_window_event_touch point) {
    android_touch_with_kind(contacts, acc, point, PORTICO_WINDOW_POINTER_TOUCH);
}

static inline void android_cancel_contacts(android_contacts *contacts, portico_window_accum *acc) {
    while (contacts->count) {
        portico_window_event_touch point = contacts->points[contacts->count - 1];
        point.phase = PORTICO_WINDOW_TOUCH_CANCEL;
        point.pressure = 0;
        android_touch(contacts, acc, point);
    }
}

#endif
