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
#define PORTICO_WINDOW_VERSION_PATCH 138

/* Version fields occupy bits 16–23, 8–15 and 0–7. */
#define PORTICO_WINDOW_VERSION_NUMBER                                                              \
    (((uint32_t)PORTICO_WINDOW_VERSION_MAJOR << 16) |                                              \
     ((uint32_t)PORTICO_WINDOW_VERSION_MINOR << 8) | (uint32_t)PORTICO_WINDOW_VERSION_PATCH)

PORTICO_WINDOW_API void portico_window_version(int *major, int *minor, int *patch);
PORTICO_WINDOW_API uint32_t portico_window_version_number(void);
/* Requires the same major and at least the requested (minor, patch).
 * Pre-1.0 ABI compatibility requires an exact version match. */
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

/* Declare the current frame's recorded host canvas content static.
 *
 * Recorded host content is opaque to ui, so backends normally keep
 * presenting every scheduled frame — including a full clear to the
 * background. When the host knows its scene is pixel-identical to what is
 * already on screen (a paused animation, a settled audio visualizer), this
 * call lets the backend skip the entire record → clear → submit → present
 * cycle for this frame: no swapchain image is committed and the GPU does no
 * host work, which unloads the compositor exactly like a host without a
 * record callback.
 *
 * The declaration covers one frame only. Any user input, a resize or buffer
 * scale change, a following portico_window_request_animation_frame, or UI damage
 * forces the next frame to present again; hosts should keep
 * calling this every frame their scene is still static. Recording content
 * after declaring it static is contradictory — the recording is skipped along
 * with the pass. No-op without an active app or without a record callback. */
PORTICO_WINDOW_API void portico_window_record_mark_static(void);
/* Zero-render skip for hosts with a record callback: after a build in which
 * the host knows the canvas content is unchanged *and* it still wants the
 * active-rate cadence to continue, call this instead of (not in addition
 * to) portico_window_record_mark_static. The frame's begin_frame → clear → record →
 * snapshot publication → present sequence is skipped entirely — no swapchain image
 * is acquired and the previous buffer stays on screen — but the *scheduling*
 * branch sees an animation request as usual, so the loop keeps running at
 * the active rate. This is exactly the "present at the media cadence while
 * build continues at display cadence" shape: one render per stage tick,
 * zero-render static in-between frames, no idle-drop to ~4 Hz.
 *
 * Semantics per frame, mutually exclusive:
 *   record           → present this frame (default when neither is called)
 *   mark_static      → skip this frame AND decay toward idle pacing
 *   request+skip     → skip this frame AND keep active pacing
 *
 * Precedence note for the request+skip pattern: a fresh
 * portico_window_request_animation_frame does NOT veto a same-frame skip — the skip
 * wins for rendering, while the request re-arms the active deadline. Any
 * input, resize/scale change, or UI damage forces a real
 * present regardless of both declarations; those events invalidate what is
 * on screen and neither per-frame declaration can have accounted for them.
 * The flag is consumed once and must be re-issued every frame. No-op
 * without an active app or without a record callback. */
PORTICO_WINDOW_API void portico_window_request_frame_skip_render(void);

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
