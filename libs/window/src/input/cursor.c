#include "input/cursor_internal.h"

#include <stdatomic.h>
#include <stdlib.h>

typedef struct cursor_tool {
    struct cursor_tool *next;
    portico_window_cursor_id id;
    cursor_resource *image;
} cursor_tool;

typedef struct cursor_state {
    cursor_backend backend;
    portico_window_cursor frame, pin, hint;
    cursor_resource *overrides[PORTICO_WINDOW_CURSOR_HIDDEN];
    cursor_tool *tools, *selected;
    cursor_selection current;
} cursor_state;

static thread_local cursor_state state;
static _Atomic uint64_t next_id = 1;

void portico_window_cursor_begin(cursor_backend backend) {
    state = (cursor_state){.backend = backend};
}

void portico_window_cursor_end(void) {
    cursor_tool *tool = state.tools;
    while (tool) {
        cursor_tool *next = tool->next;
        state.backend.destroy(tool->image);
        free(tool);
        tool = next;
    }
    for (unsigned i = 0; i < PORTICO_WINDOW_CURSOR_HIDDEN; ++i)
        if (state.overrides[i])
            state.backend.destroy(state.overrides[i]);
    state = (cursor_state){};
}

cursor_selection portico_window_cursor_current(void) {
    return state.current;
}

static portico_window_cursor normalize(portico_window_cursor c) {
    return c <= PORTICO_WINDOW_CURSOR_HIDDEN ? c : PORTICO_WINDOW_CURSOR_DEFAULT;
}

static void resolve(void) {
    cursor_selection next = {};
    if (state.frame != PORTICO_WINDOW_CURSOR_DEFAULT) {
        next.shape = state.frame;
        if (next.shape != PORTICO_WINDOW_CURSOR_HIDDEN)
            next.image = state.overrides[next.shape];
    } else if (state.selected) {
        next.image = state.selected->image;
    } else {
        next.shape = state.pin != PORTICO_WINDOW_CURSOR_DEFAULT ? state.pin : state.hint;
        if (next.shape != PORTICO_WINDOW_CURSOR_HIDDEN)
            next.image = state.overrides[next.shape];
    }
    if (next.shape == state.current.shape && next.image == state.current.image)
        return;
    state.current = next;
    state.backend.apply(next);
}

void portico_window_cursor_follow(portico_window_cursor hint) {
    state.hint = normalize(hint);
    resolve();
}

void portico_window_cursor_frame(portico_window_cursor shape) {
    if (!state.backend.apply)
        return;
    state.frame = normalize(shape);
    resolve();
}

PORTICO_WINDOW_API void portico_window_set_cursor(portico_window_cursor cursor) {
    if (!state.backend.apply)
        return;
    state.selected = nullptr;
    state.pin = normalize(cursor);
    resolve();
}

static cursor_resource *create_image(const portico_window_cursor_image_opts *opts) {
    const int32_t bytes = portico_window_cursor_image_bytes(opts);
    return bytes && state.backend.create ? state.backend.create(opts, bytes) : nullptr;
}

PORTICO_WINDOW_API bool
portico_window_set_cursor_image(portico_window_cursor cursor,
                                const portico_window_cursor_image_opts *opts) {
    if (!state.backend.apply || cursor >= PORTICO_WINDOW_CURSOR_HIDDEN)
        return false;
    cursor_resource *image = opts ? create_image(opts) : nullptr;
    if (opts && !image)
        return false;
    cursor_resource *old = state.overrides[cursor];
    state.overrides[cursor] = image;
    resolve();
    if (old)
        state.backend.destroy(old);
    return true;
}

PORTICO_WINDOW_API portico_window_cursor_id
portico_window_cursor_create(const portico_window_cursor_image_opts *opts) {
    cursor_resource *image = create_image(opts);
    if (!image)
        return 0;
    cursor_tool *tool = malloc(sizeof *tool);
    if (!tool) {
        state.backend.destroy(image);
        return 0;
    }
    *tool = (cursor_tool){.next = state.tools,
                          .id = atomic_fetch_add_explicit(&next_id, 1, memory_order_relaxed),
                          .image = image};
    state.tools = tool;
    return tool->id;
}

PORTICO_WINDOW_API bool portico_window_set_custom_cursor(portico_window_cursor_id id) {
    if (state.selected && state.selected->id == id)
        return true;
    for (cursor_tool *tool = state.tools; tool; tool = tool->next) {
        if (tool->id == id) {
            state.selected = tool;
            state.pin = PORTICO_WINDOW_CURSOR_DEFAULT;
            resolve();
            return true;
        }
    }
    return false;
}

PORTICO_WINDOW_API void portico_window_cursor_release(portico_window_cursor_id id) {
    for (cursor_tool **link = &state.tools; *link; link = &(*link)->next) {
        cursor_tool *tool = *link;
        if (tool->id != id)
            continue;
        *link = tool->next;
        if (state.selected == tool) {
            state.selected = nullptr;
            resolve();
        }
        state.backend.destroy(tool->image);
        free(tool);
        return;
    }
}
