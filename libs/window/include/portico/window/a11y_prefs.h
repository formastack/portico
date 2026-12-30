/*
 * window/a11y_prefs.h — system accessibility preference query + live watching.
 *
 * Window backends report operating-system preferences. Hosts decide how
 * to apply them. The app library forwards them to the UI context.
 *
 * Query before startup and register for full snapshots during the window
 * loop. If watching is unavailable, the startup query still works.
 *
 * Sources per platform (ADR-0075)
 *   Linux   XDG Settings portal contrast, falling back to GNOME high-contrast.
 *           GNOME enable-animations and text-scaling-factor use the same
 *           portal. Color scheme changes have their own callback in theme.h.
 *   Windows SPI_GETCLIENTAREAANIMATION, SPI_GETHIGHCONTRAST and the
 *           DPI-normalized message font height from SPI_GETNONCLIENTMETRICS.
 *           WM_SETTINGCHANGE triggers a refresh.
 *   macOS   NSWorkspace reduce-motion and increase-contrast preferences
 *           and its display options notification. Text scale stays at 1.0.
 *   Android Configuration.fontScale (text_scale),
 *           Settings.Global.animator_duration_scale (reduced_motion),
 *           Settings.Secure.high_text_contrast_enabled (high_contrast) —
 *           refreshed on startup, resume, and configuration changes.
 *
 * Missing preferences default to false for flags and 1.0 for text scale.
 */
#ifndef PORTICO_WINDOW_A11Y_PREFS_H
#define PORTICO_WINDOW_A11Y_PREFS_H

#include <portico/window/loop.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The system accessibility preferences window knows about. Value semantics:
 * read once at startup (portico_window_a11y_prefs_query), then re-read on every
 * callback from portico_window_a11y_prefs_watch. */
typedef struct portico_window_a11y_prefs {
    bool reduced_motion; /* user asked the OS to minimize animation */
    bool high_contrast;  /* user asked for a forced high-contrast theme */
    float text_scale;    /* "make text bigger"; 1.0 = default, > 1 bigger */
} portico_window_a11y_prefs;

/* Query the system accessibility preferences once at call time. Never
 * fails: unreadable fields fall back to the library defaults (false /
 * false / 1.0). Safe to call before portico_window_run. */
PORTICO_WINDOW_API portico_window_a11y_prefs portico_window_a11y_prefs_query(void);

/* Callback invoked whenever any accessibility preference changes.
 * Threading guarantee: `cb` always runs on the window main thread (the
 * thread executing portico_window_run), serialized with the event loop — the
 * same contract as portico_window_color_scheme_changed_fn. Delivery requires a
 * running portico_window_run loop; changes detected while no loop is active
 * are dropped (re-query on the next run).
 *
 * The callback receives the FULL preference set, not a delta: callers
 * apply it unconditionally, so a missed intermediate change cannot leave
 * the UI stuck at a stale half-applied state. */
typedef void (*portico_window_a11y_prefs_changed_fn)(const portico_window_a11y_prefs *prefs,
                                                     void *user);

/* Begin watching the accessibility preferences. Returns:
 *    0  watching started
 *   -1  watching unavailable (no platform support, or the settings source
 *       is unreachable). Caller falls back to portico_window_a11y_prefs_query.
 *
 * The current value is NOT reported at startup — seed with
 * portico_window_a11y_prefs_query. One watcher per process: a second call replaces
 * the registration. Hosts own this slot; the window backends keep their own
 * registration (to drive ui directly) through a separate reserved slot,
 * exactly like the theme watcher. */
[[nodiscard]] PORTICO_WINDOW_API int
portico_window_a11y_prefs_watch(portico_window_a11y_prefs_changed_fn cb, void *user);

/* Stop watching and release platform resources. Safe to call when not
 * watching. Must be called from the window main thread. */
PORTICO_WINDOW_API void portico_window_a11y_prefs_unwatch(void);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_A11Y_PREFS_H */
