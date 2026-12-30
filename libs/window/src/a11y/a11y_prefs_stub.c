/* a11y_prefs_stub.c — fallback when no platform watcher backend exists:
 * the libsystemd-less Linux build (no portal pump to ride), so live
 * watching reports unavailable. */

#include "a11y/a11y_prefs_internal.h"

#ifndef PORTICO_WINDOW_HAVE_PORTAL_WATCH

PORTICO_WINDOW_API int portico_window_a11y_prefs_watch(portico_window_a11y_prefs_changed_fn cb,
                                                       void *user) {
    (void)cb;
    (void)user;
    return -1;
}

PORTICO_WINDOW_API void portico_window_a11y_prefs_unwatch(void) { /* no-op */ }

int portico_window_a11y_prefs__watch_backend(portico_window_a11y_prefs_changed_fn cb, void *user) {
    (void)cb;
    (void)user;
    return -1;
}

void portico_window_a11y_prefs__unwatch_backend(void) { /* no-op */ }

#endif /* !PORTICO_WINDOW_HAVE_PORTAL_WATCH */
