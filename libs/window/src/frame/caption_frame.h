/* Pure cross-platform client-side caption hit-test geometry (ADR-0007).
 *
 * Shared by Win32 (physical pixels with scale > 0) and Wayland (logical
 * pixels with scale = 1.0f). All drag/maximize rectangles are in logical
 * surface coordinates. */
#ifndef PORTICO_WINDOW_CAPTION_FRAME_H
#define PORTICO_WINDOW_CAPTION_FRAME_H

#include <portico/window/cursor.h>
#include <portico/window/state.h>

/* Default logical resize-border width for backends without system frame metrics
 * (e.g. Wayland CSD when opts->resize_border <= 0). */
static constexpr float PORTICO_WINDOW_CAPTION_DEFAULT_BORDER = 6.0f;
/* Double-click maximize gesture thresholds on caption drag regions. */
static constexpr int64_t PORTICO_WINDOW_CAPTION_DOUBLE_CLICK_NS = INT64_C(400000000);
static constexpr float PORTICO_WINDOW_CAPTION_DOUBLE_CLICK_PX = 4.0f;

typedef struct portico_window_caption_frame {
    float width, height;
    float border_x, border_y;
    float scale;
    uint8_t constrained; /* cardinal portico_window_resize_edge bits that cannot resize */
    bool maximized, fullscreen;
    portico_window_rect maximize;
    portico_window_rect *drag;
    size_t drag_count, drag_capacity;
} portico_window_caption_frame;

typedef enum portico_window_caption_hit : uint32_t {
    PORTICO_WINDOW_CAPTION_CLIENT,
    PORTICO_WINDOW_CAPTION_DRAG,
    PORTICO_WINDOW_CAPTION_MAXIMIZE,
    PORTICO_WINDOW_CAPTION_RESIZE,
} portico_window_caption_hit;

static inline bool portico_window_caption_rect_contains(portico_window_rect r, float x, float y) {
    return r.w > 0.0f && r.h > 0.0f && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/* Resize has precedence over maximize and drag strips. A maximized window
 * keeps its caption strips (for drag-to-restore, double-click, and menu)
 * while disabling resize edges; fullscreen disables all caption targets.
 * Constrained edges (e.g. tiled boundaries) are masked per axis so an
 * unconstrained perpendicular edge still resizes normally. */
static inline portico_window_caption_hit
portico_window_caption_hit_test(const portico_window_caption_frame *f, float x, float y,
                                portico_window_resize_edge *edge) {
    if (!f || f->fullscreen || x < 0.0f || y < 0.0f || x >= f->width || y >= f->height)
        return PORTICO_WINDOW_CAPTION_CLIENT;
    if (!f->maximized) {
        unsigned horizontal = (f->border_x > 0.0f && x < f->border_x) ? PORTICO_WINDOW_RESIZE_LEFT
                              : (f->border_x > 0.0f && x >= f->width - f->border_x)
                                  ? PORTICO_WINDOW_RESIZE_RIGHT
                                  : 0u;
        unsigned vertical = (f->border_y > 0.0f && y < f->border_y) ? PORTICO_WINDOW_RESIZE_TOP
                            : (f->border_y > 0.0f && y >= f->height - f->border_y)
                                ? PORTICO_WINDOW_RESIZE_BOTTOM
                                : 0u;
        horizontal &= ~(unsigned)f->constrained;
        vertical &= ~(unsigned)f->constrained;
        if (horizontal || vertical) {
            if (edge)
                *edge = (portico_window_resize_edge)(horizontal | vertical);
            return PORTICO_WINDOW_CAPTION_RESIZE;
        }
    }
    if (!(f->scale > 0.0f))
        return PORTICO_WINDOW_CAPTION_CLIENT;
    const float lx = x / f->scale;
    const float ly = y / f->scale;
    if (portico_window_caption_rect_contains(f->maximize, lx, ly))
        return PORTICO_WINDOW_CAPTION_MAXIMIZE;
    for (size_t i = 0; i < f->drag_count; ++i)
        if (portico_window_caption_rect_contains(f->drag[i], lx, ly))
            return PORTICO_WINDOW_CAPTION_DRAG;
    return PORTICO_WINDOW_CAPTION_CLIENT;
}

static inline portico_window_cursor
portico_window_caption_resize_cursor(portico_window_resize_edge edge) {
    switch (edge) {
    case PORTICO_WINDOW_RESIZE_LEFT:
    case PORTICO_WINDOW_RESIZE_RIGHT:
        return PORTICO_WINDOW_CURSOR_RESIZE_EW;
    case PORTICO_WINDOW_RESIZE_TOP:
    case PORTICO_WINDOW_RESIZE_BOTTOM:
        return PORTICO_WINDOW_CURSOR_RESIZE_NS;
    case PORTICO_WINDOW_RESIZE_TOP_LEFT:
    case PORTICO_WINDOW_RESIZE_BOTTOM_RIGHT:
        return PORTICO_WINDOW_CURSOR_RESIZE_NWSE;
    case PORTICO_WINDOW_RESIZE_TOP_RIGHT:
    case PORTICO_WINDOW_RESIZE_BOTTOM_LEFT:
        return PORTICO_WINDOW_CURSOR_RESIZE_NESW;
    default:
        return PORTICO_WINDOW_CURSOR_DEFAULT;
    }
}

#endif /* PORTICO_WINDOW_CAPTION_FRAME_H */
