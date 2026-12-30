#ifndef PORTICO_WINDOW_FD_OBSERVE_H
#define PORTICO_WINDOW_FD_OBSERVE_H
#include <stdint.h>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif
typedef enum window_resource : uint32_t {
    WINDOW_HCURSOR,
    WINDOW_FD_CURSOR,
    WINDOW_FD_DISPLAY,
    WINDOW_FD_DRAG_WRITE,
    WINDOW_FD_KEYMAP,
    WINDOW_FD_PIPE_READ,
    WINDOW_FD_PIPE_WRITE,
    WINDOW_FD_PRIMARY_WRITE,
    WINDOW_FD_REPEAT,
    WINDOW_FD_SELECTION_WRITE,
    WINDOW_FD_WAKEUP,
    WINDOW_FD_WATCH_PIPE,
    WINDOW_WL_BUFFER,
    WINDOW_WL_SURFACE,
    WINDOW_RESOURCE_COUNT
} window_resource;

void portico_window_process_acquire(window_resource kind);
void portico_window_process_release(window_resource kind);
void portico_window_process_report(void);
static inline void portico_window_fd_open_record(int fd, window_resource kind) {
    if (fd >= 0)
        portico_window_process_acquire(kind);
}
static inline void portico_window_fd_release_record(window_resource kind) {
    portico_window_process_release(kind);
}
static inline void portico_window_fd_close_record(int fd, window_resource kind) {
    if (fd < 0)
        return;
    portico_window_process_release(kind);
#if defined(__unix__) || defined(__APPLE__)
    close(fd);
#endif
}
#endif
