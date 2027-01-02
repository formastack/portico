/* One selector per native run. A backend owns its native image representation
 * and replays the current selection on focus and density changes. */
#ifndef PORTICO_WINDOW_CURSOR_INTERNAL_H
#define PORTICO_WINDOW_CURSOR_INTERNAL_H

#include "input/cursor_image.h"

typedef struct cursor_resource cursor_resource;
typedef struct cursor_selection {
    portico_window_cursor shape;
    cursor_resource *image;
} cursor_selection;

typedef struct cursor_backend {
    cursor_resource *(*create)(const portico_window_cursor_image_opts *opts, int32_t bytes);
    void (*destroy)(cursor_resource *image);
    void (*apply)(cursor_selection selection);
} cursor_backend;

void portico_window_cursor_begin(cursor_backend backend);
void portico_window_cursor_end(void);
void portico_window_cursor_follow(portico_window_cursor hint);
/* Highest-precedence cursor layer for framework-managed client window frames
 * (e.g. Wayland CSD resize edges). Passing DEFAULT releases the override. */
void portico_window_cursor_frame(portico_window_cursor shape);
cursor_selection portico_window_cursor_current(void);

#endif
