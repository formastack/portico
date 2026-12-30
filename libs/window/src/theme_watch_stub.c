/* theme_watch_stub.c — fallback when libsystemd is not available.
 *
 * Reports the live-watching feature as unavailable. Callers fall back to
 * the startup-only portico_window_query_system_color_scheme().
 */

#include "theme_watch_internal.h"

#ifndef PORTICO_WINDOW_HAVE_PORTAL_WATCH

#include <portico/window/theme.h>

PORTICO_WINDOW_API int portico_window_color_scheme_watch(portico_window_color_scheme_changed_fn cb,
                                                         void *user) {
    (void)cb;
    (void)user;
    return -1;
}

PORTICO_WINDOW_API void portico_window_color_scheme_unwatch(void) { /* no-op */ }

int portico_window_theme__watch_backend(portico_window_color_scheme_changed_fn cb, void *user) {
    (void)cb;
    (void)user;
    return -1;
}

void portico_window_theme__unwatch_backend(void) { /* no-op */ }

#endif /* !PORTICO_WINDOW_HAVE_PORTAL_WATCH */
