#ifndef PORTICO_WINDOW_LOOP_H
#define PORTICO_WINDOW_LOOP_H

#include <portico/window/event.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== */
/*  Visibility                                                        */
/* ================================================================== */

#if defined(_WIN32) && !defined(PORTICO_WINDOW_STATIC)
#ifdef PORTICO_WINDOW_BUILDING
#define PORTICO_WINDOW_API __declspec(dllexport)
#else
#define PORTICO_WINDOW_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define PORTICO_WINDOW_API __attribute__((visibility("default")))
#else
#define PORTICO_WINDOW_API
#endif

#define PORTICO_WINDOW_VERSION_MAJOR 0
#define PORTICO_WINDOW_VERSION_MINOR 0
#define PORTICO_WINDOW_VERSION_PATCH 11

/* Version fields occupy bits 16–23, 8–15 and 0–7. */
#define PORTICO_WINDOW_VERSION_NUMBER                                                              \
    (((uint32_t)PORTICO_WINDOW_VERSION_MAJOR << 16) |                                              \
     ((uint32_t)PORTICO_WINDOW_VERSION_MINOR << 8) | (uint32_t)PORTICO_WINDOW_VERSION_PATCH)

PORTICO_WINDOW_API void portico_window_version(int *major, int *minor, int *patch);
PORTICO_WINDOW_API uint32_t portico_window_version_number(void);
/* Return true only for an exact match with the loaded library version. */
PORTICO_WINDOW_API bool portico_window_version_check(int major, int minor, int patch);
PORTICO_WINDOW_API const char *portico_window_version_string(void);

/* ================================================================== */
/*  Application                                                       */
/* ================================================================== */

/* The UI layer plugged into the frame loop; defined in <portico/window/host.h>. */
typedef struct portico_window_ui_host portico_window_ui_host;

typedef struct portico_window_input portico_window_input;
typedef struct portico_window_presenter portico_window_presenter;
typedef struct portico_window_point {
    float x, y;
} portico_window_point;
typedef struct portico_window_rect {
    float x, y, w, h;
} portico_window_rect;

typedef enum portico_window_surface_kind : uint32_t {
    PORTICO_WINDOW_SURFACE_WAYLAND,
    PORTICO_WINDOW_SURFACE_WIN32,
    PORTICO_WINDOW_SURFACE_ANDROID,
    PORTICO_WINDOW_SURFACE_COCOA,
} portico_window_surface_kind;

/* Borrowed until detach. Wayland uses wl_display and wl_surface, Win32
 * HINSTANCE and HWND, Android ANativeWindow, Cocoa CAMetalLayer. Extents
 * are in pixels. The native host retains ownership of both handles. */
typedef struct portico_window_surface {
    portico_window_surface_kind kind;
    void *display, *window;
    uint32_t width, height;
    float scale;
} portico_window_surface;

typedef struct portico_window_opts {
    const char *title, *app_id;
    int32_t width, height;
    bool dark, log_raw, client_side_decorations;
    portico_window_event_fn on_event;
    void *user;
    /* On the window thread. A successful attach is paired with detach,
     * including surface replacement on Android. Return false to report
     * failure. Call portico_window_close() for an ordinary exit.
     * Frame owns the native buffer commit and receives the latest size. */
    bool (*attach)(void *user, const portico_window_surface *surface);
    void (*detach)(void *user);
    bool (*frame)(void *user, const portico_window_surface *surface,
                  const portico_window_input *input);
    /* Optional engine integration. A presenter replaces attach/detach/frame. */
    const portico_window_ui_host *ui;
    const portico_window_presenter *presenter;
} portico_window_opts;

/* Monotonic time in nanoseconds: the clock every pacing deadline and wake
 * timer in this library uses (CLOCK_MONOTONIC on POSIX, QueryPerformanceCounter
 * on Windows). Only differences are meaningful; the epoch is unspecified.
 * Callable from any thread, with or without an active app. */
[[nodiscard]] PORTICO_WINDOW_API int64_t portico_window_now_ns(void);

/* Request one more frame at the backend's active animation cadence.
 *
 * Call this from a UI-frame or record callback while time-based host content is
 * still moving. Repeating the request every frame sustains the animation;
 * stopping lets the backend return to its low-power idle cadence. The call is
 * thread-affine to portico_window_run and is a no-op outside an active app; from
 * any foreign thread, wake the loop through portico_window_post_to_main_thread
 * and call portico_window_request_animation_frame from the posted callback. */
PORTICO_WINDOW_API void portico_window_request_animation_frame(void);

/* Schedule a one-shot wake of the main event loop after at most `delay_ms`
 * milliseconds (ADR-0178).
 *
 * Designed for demand-driven hosts that reach full quiescence (0% CPU) yet
 * own periodic or debounced deadlines — such as a custom editor's caret blink
 * flip or an idle autosave timer. Multiple calls within one frame keep the
 * earliest deadline; `delay_ms == 0` is clamped to 1 ms so the loop never busy
 * spins. Consumed once reached; thread-affine to portico_window_run. */
PORTICO_WINDOW_API void portico_window_schedule_wake_ms(uint32_t delay_ms);

/* Per-frame rendering and pacing policy for hosts with custom frame content
 * (ADR-0008). Consumed once per frame and reset to PRESENT; re-issue on every
 * frame that should skip rendering. Any user input, resize or scale change, or
 * UI damage overrides SKIP and STATIC and forces a real present. */
typedef enum portico_window_frame_policy : uint32_t {
    /* Render and present this frame normally (default). */
    PORTICO_WINDOW_FRAME_PRESENT = 0,
    /* Skip rendering and presentation for this frame while keeping active-rate
     * cadence alive (e.g. a host pacing at media cadence without dropping to
     * idle). A fresh portico_window_request_animation_frame does not veto SKIP. */
    PORTICO_WINDOW_FRAME_SKIP = 1,
    /* Skip rendering and presentation for this frame and allow the pacer to
     * decay toward idle / quiescent cadence. A fresh
     * portico_window_request_animation_frame overrides STATIC. */
    PORTICO_WINDOW_FRAME_STATIC = 2,
} portico_window_frame_policy;

/* Declare the rendering and pacing policy for the current frame (ADR-0008).
 * Thread-affine to portico_window_run; no-op outside an active app or for
 * hosts without custom frame content. */
PORTICO_WINDOW_API void portico_window_set_frame_policy(portico_window_frame_policy policy);

/* ================================================================== */
/*  Cross-thread delivery                                             */
/* ================================================================== */

/* Callback queued by portico_window_post_to_main_thread, run on the window main
 * thread (the thread executing portico_window_run). */
typedef void (*portico_window_main_thread_fn)(void *user);

/* Post fn(user) to the window main thread.
 *
 * Thread-safe. The loop invokes each accepted callback exactly once on
 * its own thread, outside the UI frame, in queue order. Posting alone
 * does not request a paint. Teardown rejects new posts and drains accepted
 * work before stopping the host, including work queued during startup.
 *
 * In a headless callback, posts target that session. Otherwise a running
 * native loop takes precedence. With only headless sessions, a post goes
 * to the caller's most recent live session or, on an unbound worker, the
 * sole live session. Keep user data valid until the callback runs.
 *
 * Returns 0 when queued. On -1 (no unambiguous live target, null callback
 * or allocation failure), the callback never runs and user stays with
 * the caller. */
[[nodiscard]] PORTICO_WINDOW_API int
portico_window_post_to_main_thread(portico_window_main_thread_fn fn, void *user);

/* Run one window loop on the calling thread. Concurrent and nested runs
 * fail. The opts, callbacks and user data must stay valid through return.
 * On Wayland the first buffer commit maps the window.
 * Returns 0 on success,
 * non-zero on platform failure (no display, attachment failure, etc.). */
[[nodiscard]] PORTICO_WINDOW_API int portico_window_run(const portico_window_opts *opts);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_LOOP_H */
