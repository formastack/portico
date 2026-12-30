/* Native handles can outlive any particular rendering device. Track each
 * kind in a fixed array shared by all window backends. */
#include "fd_observe.h"
#include <stdatomic.h>
#include <stdio.h>

static atomic_int live[WINDOW_RESOURCE_COUNT];
static const char *const labels[] = {
    [WINDOW_HCURSOR] = "HCURSOR",
    [WINDOW_FD_CURSOR] = "fd_cursor",
    [WINDOW_FD_DISPLAY] = "fd_display",
    [WINDOW_FD_DRAG_WRITE] = "fd_drag_write",
    [WINDOW_FD_KEYMAP] = "fd_keymap",
    [WINDOW_FD_PIPE_READ] = "fd_pipe_read",
    [WINDOW_FD_PIPE_WRITE] = "fd_pipe_write",
    [WINDOW_FD_PRIMARY_WRITE] = "fd_primary_write",
    [WINDOW_FD_REPEAT] = "fd_repeat",
    [WINDOW_FD_SELECTION_WRITE] = "fd_selection_write",
    [WINDOW_FD_WAKEUP] = "fd_wakeup",
    [WINDOW_FD_WATCH_PIPE] = "fd_watch_pipe",
    [WINDOW_WL_BUFFER] = "wl_buffer",
    [WINDOW_WL_SURFACE] = "wl_surface",
};
static_assert(sizeof labels / sizeof *labels == WINDOW_RESOURCE_COUNT,
              "every resource needs a label");
void portico_window_process_acquire(window_resource kind) {
    atomic_fetch_add_explicit(&live[kind], 1, memory_order_relaxed);
}
void portico_window_process_release(window_resource kind) {
    atomic_fetch_sub_explicit(&live[kind], 1, memory_order_relaxed);
}
void portico_window_process_report(void) {
    for (unsigned i = 0; i < WINDOW_RESOURCE_COUNT; ++i) {
        int count = atomic_load_explicit(&live[i], memory_order_relaxed);
        if (count)
            fprintf(stderr, "window resource imbalance %s: %d\n", labels[i], count);
    }
}
