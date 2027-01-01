#ifndef PORTICO_WINDOW_ANDROID_H
#define PORTICO_WINDOW_ANDROID_H

#include <portico/window/loop.h>

#ifdef __cplusplus
extern "C" {
#endif

struct android_app;
struct AInputEvent;

/* Portico's per-Activity budget for transient state, in bytes. Android
 * shares transaction space with the rest of the Activity and system. */
#define PORTICO_WINDOW_ANDROID_MAX_STATE_SIZE (64u * 1024u)

typedef struct portico_window_android_opts {
    struct android_app *app;
    /* Optional, runs on the glue looper during APP_CMD_SAVE_STATE. Return
     * bytes for an immediate copy before control returns to the application.
     * Null, empty or oversized snapshots are omitted. Keep state versioned,
     * non-sensitive and within PORTICO_WINDOW_ANDROID_MAX_STATE_SIZE.
     * Read app->savedState before entering the loop. */
    const void *(*save_state)(size_t *size, void *user);
    void *user;
    /* Opt in only if all host resources can be recreated by a fresh start
     * after stop. One device restart is allowed per run. */
    bool recover_device;
    /* Called before keyboard/touch translation. Return true to consume. */
    bool (*on_input)(void *user, const struct AInputEvent *event);
    /* Forget held input on loss of focus, input queue, surface or activity.
     * Idempotent. May repeat before another event arrives. */
    void (*on_input_cancel)(void *user);
} portico_window_android_opts;

/* Call from the NDK native_app_glue android_main before portico_window_run
 * or portico_app_run. The next run on this thread borrows app until destruction
 * of the NativeActivity. It owns app's command and input callbacks during the
 * run. Pass nullptr to clear a binding before starting. */
PORTICO_WINDOW_API void portico_window_android_bind(const portico_window_android_opts *opts);

/* NativeActivity's visible content rectangle in upright logical pixels.
 * Call on the window thread. Returns false and leaves *out untouched until
 * the OS reports a nonempty rectangle, or outside a live window. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_android_content_rect(portico_window_rect *out);

/* Request that the visible activity prevent automatic screen timeout.
 * Call on the window thread while resumed. Repeated requests are coalesced.
 * Pause releases the request. Reapply when rendering resumes. Returns false
 * outside the loop or when enabling on a paused or closing activity. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_android_set_keep_screen_on(bool enabled);

/* Hide system bars with transient swipe access on PorticoActivity.
 * Same thread and pause policy as keep_screen_on. Returns false if
 * the Java bridge cannot post the change. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_android_set_immersive(bool enabled);

/* Route committed system Back gestures through the Escape key event seam.
 * Call on the window thread with PorticoActivity. Disabled by default. The
 * keyboard keeps priority. Safe to repeat each frame. Returns false outside
 * the loop, without the Java bridge or on failure to post an update. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_android_set_back_as_escape(bool enabled);

#ifdef __cplusplus
}
#endif

#endif
