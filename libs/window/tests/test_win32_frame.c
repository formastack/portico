/* The nonclient geometry contract also runs on platform-neutral CI. */
#include "optics_test.h"
#include "win32/frame.h"

int main(void) {
    const w32_span work = {-1366, 1366}, suggested = {-1250, 1024};
    w32_span placement = w32_initial_span(work, suggested, 960);
    OT_EXPECT(placement.origin == -1250 && placement.size == 960);
    placement = w32_initial_span(work, suggested, 1380 * 1.25);
    OT_EXPECT(placement.origin == suggested.origin && placement.size == suggested.size);
    placement = w32_initial_span(work, suggested, 1300);
    OT_EXPECT(placement.origin == -1300 && placement.size == 1300);
    placement = w32_initial_span((w32_span){40, 728}, (w32_span){0, 980}, 860);
    OT_EXPECT(placement.origin == 40 && placement.size == 728);

    portico_window_rect drag[] = {{0, 0, 100, 30}, {150, 0, 30, 30}};
    w32_frame frame = {.width = 300,
                       .height = 150,
                       .border_x = 8,
                       .border_y = 9,
                       .scale = 1.5f,
                       .maximize = {80, 10, 20, 20},
                       .drag = drag,
                       .drag_count = 2};
    const struct {
        int x, y;
        portico_window_resize_edge edge;
    } edges[] = {
        {0, 0, PORTICO_WINDOW_RESIZE_TOP_LEFT},         {200, 8, PORTICO_WINDOW_RESIZE_TOP},
        {299, 0, PORTICO_WINDOW_RESIZE_TOP_RIGHT},      {292, 85, PORTICO_WINDOW_RESIZE_RIGHT},
        {292, 141, PORTICO_WINDOW_RESIZE_BOTTOM_RIGHT}, {45, 149, PORTICO_WINDOW_RESIZE_BOTTOM},
        {0, 149, PORTICO_WINDOW_RESIZE_BOTTOM_LEFT},    {7, 45, PORTICO_WINDOW_RESIZE_LEFT},
    };
    portico_window_resize_edge edge = {};
    for (size_t i = 0; i < sizeof edges / sizeof edges[0]; ++i) {
        OT_EXPECT(w32_frame_hit_test(&frame, edges[i].x, edges[i].y, &edge) == W32_FRAME_RESIZE);
        OT_EXPECT(edge == edges[i].edge);
    }
    OT_EXPECT(w32_frame_hit_test(&frame, -1, 42, &edge) == W32_FRAME_CLIENT);
    OT_EXPECT(w32_frame_hit_test(&frame, 8, 9, &edge) == W32_FRAME_DRAG);
    OT_EXPECT(w32_frame_hit_test(&frame, 120, 15, &edge) == W32_FRAME_MAXIMIZE);
    OT_EXPECT(w32_frame_hit_test(&frame, 150, 15, &edge) == W32_FRAME_CLIENT);
    OT_EXPECT(w32_frame_hit_test(&frame, 225, 15, &edge) == W32_FRAME_DRAG);
    frame.maximized = true;
    OT_EXPECT(w32_frame_hit_test(&frame, 0, 0, &edge) == W32_FRAME_DRAG);
    OT_EXPECT(w32_frame_hit_test(&frame, 299, 149, &edge) == W32_FRAME_CLIENT);
    frame.fullscreen = true;
    OT_EXPECT(w32_frame_hit_test(&frame, 0, 0, &edge) == W32_FRAME_CLIENT);
    OT_EXPECT(w32_frame_hit_test(&frame, 120, 15, &edge) == W32_FRAME_CLIENT);

    /* Shared caption frame: constrained edge masking and resize cursors (ADR-0007). */
    portico_window_caption_frame cframe = {
        .width = 400.0f,
        .height = 300.0f,
        .border_x = 6.0f,
        .border_y = 6.0f,
        .scale = 1.0f,
        .constrained = PORTICO_WINDOW_RESIZE_TOP,
        .drag = drag,
        .drag_count = 2,
    };
    OT_EXPECT(portico_window_caption_hit_test(&cframe, 2.0f, 2.0f, &edge) ==
              PORTICO_WINDOW_CAPTION_RESIZE);
    OT_EXPECT(edge == PORTICO_WINDOW_RESIZE_LEFT);
    OT_EXPECT(portico_window_caption_resize_cursor(edge) == PORTICO_WINDOW_CURSOR_RESIZE_EW);
    /* Top edge constrained with drag strip underneath falls through to drag. */
    OT_EXPECT(portico_window_caption_hit_test(&cframe, 50.0f, 2.0f, &edge) ==
              PORTICO_WINDOW_CAPTION_DRAG);
    OT_EXPECT(portico_window_caption_resize_cursor(PORTICO_WINDOW_RESIZE_TOP_LEFT) ==
              PORTICO_WINDOW_CURSOR_RESIZE_NWSE);
    OT_EXPECT(portico_window_caption_resize_cursor(PORTICO_WINDOW_RESIZE_TOP_RIGHT) ==
              PORTICO_WINDOW_CURSOR_RESIZE_NESW);
    OT_EXPECT(portico_window_caption_resize_cursor(PORTICO_WINDOW_RESIZE_BOTTOM) ==
              PORTICO_WINDOW_CURSOR_RESIZE_NS);
    return OT_REPORT();
}
