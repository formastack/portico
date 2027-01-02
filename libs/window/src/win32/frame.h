/* Pure Win32 client-frame geometry. Delegates hit testing to the shared
 * caption_frame.h geometry (ADR-0007). The resize border is in physical pixels;
 * only the app's painted regions are in logical coordinates. */
#ifndef PORTICO_WINDOW_WIN32_FRAME_H
#define PORTICO_WINDOW_WIN32_FRAME_H

#include "frame/caption_frame.h"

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
    float resize_border; /* logical override from opts->resize_border; <= 0 uses system metrics */
    bool maximized, fullscreen;
    portico_window_rect maximize;
    portico_window_rect *drag;
    size_t drag_count, drag_capacity;
} w32_frame;

typedef portico_window_caption_hit w32_frame_hit;

static constexpr w32_frame_hit W32_FRAME_CLIENT = PORTICO_WINDOW_CAPTION_CLIENT;
static constexpr w32_frame_hit W32_FRAME_DRAG = PORTICO_WINDOW_CAPTION_DRAG;
static constexpr w32_frame_hit W32_FRAME_MAXIMIZE = PORTICO_WINDOW_CAPTION_MAXIMIZE;
static constexpr w32_frame_hit W32_FRAME_RESIZE = PORTICO_WINDOW_CAPTION_RESIZE;

static inline w32_frame_hit w32_frame_hit_test(const w32_frame *f, int x, int y,
                                               portico_window_resize_edge *edge) {
    const portico_window_caption_frame shared = {
        .width = (float)f->width,
        .height = (float)f->height,
        .border_x = (float)f->border_x,
        .border_y = (float)f->border_y,
        .scale = f->scale,
        .maximized = f->maximized,
        .fullscreen = f->fullscreen,
        .maximize = f->maximize,
        .drag = f->drag,
        .drag_count = f->drag_count,
        .drag_capacity = f->drag_capacity,
    };
    return portico_window_caption_hit_test(&shared, (float)x, (float)y, edge);
}

#endif
