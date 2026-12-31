/* Platform-independent source negotiation. In Wayland the native ASK bit
 * has the value of the public LINK bit. Cocoa uses a different MOVE bit. */
#include "input/drag.h"
#include "optics_test.h"

typedef struct result {
    portico_window_dnd_action action;
    unsigned finished, cancelled;
} result;

static void finished(portico_window_dnd_action action, void *user) {
    result *r = user;
    r->action = action;
    ++r->finished;
}

static void cancelled(void *user) {
    result *r = user;
    ++r->cancelled;
}

int main(void) {
    const portico_window_drag_actions wayland = {.copy = 1, .move = 2, .ask = 4};
    const portico_window_drag_actions cocoa = {.copy = 1, .move = 16, .link = 2};
    const portico_window_drag_actions win32 = {.copy = 1, .move = 2, .link = 4};
    const uint32_t copy = PORTICO_WINDOW_DND_ACTION_COPY, move = PORTICO_WINDOW_DND_ACTION_MOVE;
    const uint32_t ask = PORTICO_WINDOW_DND_ACTION_ASK, link = PORTICO_WINDOW_DND_ACTION_LINK;
    OT_EXPECT(portico_window_drag_offer(wayland, 0) == 0);
    OT_EXPECT(portico_window_drag_offer(wayland, move) == 2);
    OT_EXPECT(portico_window_drag_offer(wayland, link | ask) == 0);
    OT_EXPECT(portico_window_drag_offer(wayland, copy | ask) == 5);
    OT_EXPECT(portico_window_drag_offer(cocoa, move | ask) == 16);
    OT_EXPECT(portico_window_drag_offer(win32, ask | link) == 4);

    result r = {};
    portico_window_drag drag = {
        .actions = move | ask,
        .callbacks = {.finished = finished, .cancelled = cancelled, .user = &r}};
    portico_window_drag_complete(wayland, drag, 2);
    OT_EXPECT(r.finished == 1 && !r.cancelled && r.action == move);
    for (uint32_t rejected = 0; rejected < 6; ++rejected) {
        if (rejected != 2)
            portico_window_drag_complete(wayland, drag, rejected);
    }
    OT_EXPECT(r.finished == 1 && r.cancelled == 5);
    portico_window_drag_complete(cocoa, drag, 16);
    OT_EXPECT(r.finished == 2 && r.action == move);
    drag.actions = copy | link;
    portico_window_drag_complete(win32, drag, 4);
    OT_EXPECT(r.finished == 3 && r.action == link);
    portico_window_drag_complete(wayland, drag, 1);
    OT_EXPECT(r.finished == 4 && r.action == copy);
    portico_window_drag_complete(cocoa, drag, 3);
    OT_EXPECT(r.finished == 4 && r.cancelled == 6);

    portico_window_dnd_source text = {.static_text = "a\0b", .static_text_len = 3};
    OT_EXPECT(!portico_window_drag_has_text(&text));
    text.static_text_len = 1;
    OT_EXPECT(portico_window_drag_has_text(&text));
    return OT_REPORT();
}
