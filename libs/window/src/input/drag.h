/* Backends declare their native operation bits. Only a concrete operation
 * offered by this source may be reported to application code. */
#ifndef PORTICO_WINDOW_INPUT_DRAG_H
#define PORTICO_WINDOW_INPUT_DRAG_H

#include <portico/window/dnd.h>
#include <string.h>

typedef struct portico_window_drag_actions {
    uint32_t copy, move, link, ask;
} portico_window_drag_actions;

/* Keep only the part of the source needed after start returns. */
typedef struct portico_window_drag {
    uint32_t actions;
    portico_window_dnd_source_callbacks callbacks;
} portico_window_drag;

[[nodiscard]] static inline bool
portico_window_drag_has_text(const portico_window_dnd_source *source) {
    return source->static_text && source->static_text_len && source->static_text_len < SIZE_MAX &&
           !memchr(source->static_text, 0, source->static_text_len);
}

[[nodiscard]] static inline uint32_t portico_window_drag_offer(portico_window_drag_actions map,
                                                               uint32_t actions) {
    uint32_t mask = 0;
    if (actions & PORTICO_WINDOW_DND_ACTION_COPY)
        mask |= map.copy;
    if (actions & PORTICO_WINDOW_DND_ACTION_MOVE)
        mask |= map.move;
    if (actions & PORTICO_WINDOW_DND_ACTION_LINK)
        mask |= map.link;
    /* ASK is provisional. A destination must still choose a final action. */
    if (mask && (actions & PORTICO_WINDOW_DND_ACTION_ASK))
        mask |= map.ask;
    return mask;
}

static inline void portico_window_drag_complete(portico_window_drag_actions map,
                                                portico_window_drag drag, uint32_t selected) {
    portico_window_dnd_action action = PORTICO_WINDOW_DND_ACTION_NONE;
    if (selected && selected == map.copy)
        action = PORTICO_WINDOW_DND_ACTION_COPY;
    else if (selected && selected == map.move)
        action = PORTICO_WINDOW_DND_ACTION_MOVE;
    else if (selected && selected == map.link)
        action = PORTICO_WINDOW_DND_ACTION_LINK;

    if (drag.actions & action) {
        if (drag.callbacks.finished)
            drag.callbacks.finished(action, drag.callbacks.user);
    } else if (drag.callbacks.cancelled) {
        drag.callbacks.cancelled(drag.callbacks.user);
    }
}

#endif
