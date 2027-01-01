/* Pure Win32 client-frame geometry. The resize border is in physical pixels.
 * Only the app's painted regions are in logical coordinates. */
#ifndef PORTICO_WINDOW_WIN32_FRAME_H
#define PORTICO_WINDOW_WIN32_FRAME_H

#include <portico/window/state.h>

typedef struct w32_span {
    int origin, size;
} w32_span;

/* The normal placement must remain reachable after restoring. Preserve
 * requested sizes that fit. Use the shell's own suggested size otherwise,
 * independently per axis, including monitors with negative coordinates. */
static inline w32_span w32_initial_span(w32_span work, w32_span suggested, double requested) {
    int size = requested > 0 && requested <= work.size ? (int)(requested + 0.5) : suggested.size;
    if (size <= 0 || size > work.size)
        size = work.size;
    int origin = suggested.origin;
    if (origin < work.origin)
        origin = work.origin;
    if (origin > work.origin + work.size - size)
        origin = work.origin + work.size - size;
    return (w32_span){origin, size};
}

typedef struct w32_frame {
    int width, height, border_x, border_y;
    float scale;
    bool maximized, fullscreen;
    portico_window_rect maximize;
    portico_window_rect *drag;
    size_t drag_count, drag_capacity;
} w32_frame;

static inline bool w32_rect_contains(portico_window_rect r, float x, float y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/* Resize has precedence over the drag strip. A maximized client still owns
 * its caption, but fullscreen removes all non-client hit targets. */
typedef enum w32_frame_hit : uint32_t {
    W32_FRAME_CLIENT,
    W32_FRAME_DRAG,
    W32_FRAME_MAXIMIZE,
    W32_FRAME_RESIZE,
} w32_frame_hit;

static inline w32_frame_hit w32_frame_hit_test(const w32_frame *f, int x, int y,
                                               portico_window_resize_edge *edge) {
    if (f->fullscreen || x < 0 || y < 0 || x >= f->width || y >= f->height)
        return W32_FRAME_CLIENT;
    if (!f->maximized) {
        unsigned horizontal = x < f->border_x               ? PORTICO_WINDOW_RESIZE_LEFT
                              : x >= f->width - f->border_x ? PORTICO_WINDOW_RESIZE_RIGHT
                                                            : 0;
        unsigned vertical = y < f->border_y                ? PORTICO_WINDOW_RESIZE_TOP
                            : y >= f->height - f->border_y ? PORTICO_WINDOW_RESIZE_BOTTOM
                                                           : 0;
        if (horizontal || vertical) {
            *edge = (portico_window_resize_edge)(horizontal | vertical);
            return W32_FRAME_RESIZE;
        }
    }
    if (!(f->scale > 0))
        return W32_FRAME_CLIENT;
    const float lx = (float)x / f->scale, ly = (float)y / f->scale;
    if (w32_rect_contains(f->maximize, lx, ly))
        return W32_FRAME_MAXIMIZE;
    for (size_t i = 0; i < f->drag_count; ++i)
        if (w32_rect_contains(f->drag[i], lx, ly))
            return W32_FRAME_DRAG;
    return W32_FRAME_CLIENT;
}

#endif
