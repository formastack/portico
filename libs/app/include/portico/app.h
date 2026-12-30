/* Application shell joining Portico UI to native windows and headless
 * sessions through the Optics render adapter. The application chooses
 * navigation, persistent state and background behavior.
 *
 *     portico_app_run(&(portico_app_opts){
 *         .title = "Hello",
 *         .build = build,          // immediate-mode ui widgets, every frame
 *     });
 *
 * The shell creates the UI context, translates portico_window_input into
 * portico_ui_input and publishes immutable UI snapshots to the render
 * adapter. It connects the toolkit to the platform's theme, accessibility,
 * clipboard and drag-and-drop services.
 *
 * Use <portico/window.h> directly for window control, cursors, file dialogs
 * and capability queries.
 */
#ifndef PORTICO_APP_H
#define PORTICO_APP_H

#include <stdbool.h>
#include <stdint.h>

#include <optics/gfx/core.h>
#include <portico/render/headless.h>
#include <portico/ui.h>
#include <portico/window.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && !defined(PORTICO_APP_STATIC)
#ifdef PORTICO_APP_BUILDING
#define PORTICO_APP_API __declspec(dllexport)
#else
#define PORTICO_APP_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define PORTICO_APP_API __attribute__((visibility("default")))
#else
#define PORTICO_APP_API
#endif

#define PORTICO_APP_VERSION_MAJOR 0
#define PORTICO_APP_VERSION_MINOR 0
#define PORTICO_APP_VERSION_PATCH 138

/* Packed integer version, monotonic — identical layout to
 * OPTICS_GFX_VERSION_NUMBER (major in bits 16..23, minor 8..15, patch 0..7). */
#define PORTICO_APP_VERSION_NUMBER                                                                 \
    (((uint32_t)PORTICO_APP_VERSION_MAJOR << 16) | ((uint32_t)PORTICO_APP_VERSION_MINOR << 8) |    \
     (uint32_t)PORTICO_APP_VERSION_PATCH)

PORTICO_APP_API void portico_app_version(int *major, int *minor, int *patch);
PORTICO_APP_API uint32_t portico_app_version_number(void);
/* Return true only for an exact match with the loaded library version. */
PORTICO_APP_API bool portico_app_version_check(int major, int minor, int patch);
PORTICO_APP_API const char *portico_app_version_string(void);

/* Per-frame build callback. `ui` is live inside an open portico_ui_begin/portico_ui_end
 * pair; `in` is the input ui is consuming this frame (read-only — filter
 * events in `on_event`, before they are folded). */
typedef void (*portico_app_build_fn)(portico_ui *ui, const portico_ui_input *in, void *user);

/* `start` runs after UI creation and before the first frame. Returning false
 * aborts setup. The shell calls `stop` before releasing the UI context if
 * `start` was absent or returned true. A headless CPU session supplies
 * nullptr for the device. Android device recovery may repeat this pair.
 * Observe application pause and resume separately through `on_event`.
 *
 * Per-node state destructors (ADR-0198) for surviving nodes run when the
 * context is released. Keep data they use alive through teardown. */
typedef bool (*portico_app_start_fn)(portico_ui *ui, optics_gfx_device *device, void *user);
typedef void (*portico_app_stop_fn)(portico_ui *ui, optics_gfx_device *device, void *user);

/* Live-region announcement sink (ADR-0191). `text` is borrowed for the call. */
typedef void (*portico_app_announce_fn)(const char *text, portico_ui_announcement_priority priority,
                                        void *user);

/* Semantic interaction feedback sink (ADR-0213). `event` is borrowed for the
 * call; map it to audio, haptics, or telemetry in host code. */
typedef void (*portico_app_feedback_fn)(const portico_ui_feedback_event *event, void *user);

/* Runtime DevTools activation policy (ADR-0195). Only takes effect when the
 * library is built with DevTools enabled (-Ddevtools=enabled, or auto in debug
 * builds). Release builds compile DevTools out completely. */
typedef enum portico_app_devtools_mode : uint32_t {
    PORTICO_APP_DEVTOOLS_OFF = 0, /* default: disabled */
    PORTICO_APP_DEVTOOLS_ENV = 1, /* enabled when PORTICO_DEVTOOLS=1 or =open */
    PORTICO_APP_DEVTOOLS_ON = 2,  /* platform shortcut active immediately */
} portico_app_devtools_mode;

typedef struct portico_app_opts {
    const char *title;  /* window title (UTF-8, optional)        */
    const char *app_id; /* desktop application id (optional)     */
    int32_t width;      /* initial logical width (0 = default)   */
    int32_t height;     /* initial logical height (0 = default)  */
    bool dark;          /* force dark; false = follow the system */
    bool log_raw;       /* log folded input to stderr            */
    bool no_clear;      /* keep content rendered in `prepare`    */
    bool
        client_side_decorations; /* Wayland host draws its own controls, without negotiating SSD. */
    portico_window_event_fn on_event;  /* pre-fold event interception (optional) */
    portico_app_start_fn start;        /* resource setup (optional)             */
    portico_app_stop_fn stop;          /* resource teardown (optional)          */
    portico_app_build_fn build;        /* per-frame UI build (optional)         */
    portico_render_record_fn record;   /* host canvas content under the UI (optional) */
    portico_render_prepare_fn prepare; /* pre-canvas GPU pass (optional)        */
    void *user;                        /* passed to every callback              */
    /* Runtime in-process DevTools (ADR-0195). Off by default. The toggle is
     * Ctrl+Shift+I under the PC key convention and Cmd+Option+I under MAC. */
    portico_app_devtools_mode devtools;
    /* Live-region sink (ADR-0191). The app drains ui's bounded announcement
     * ring once per frame and hands each message to this callback; the host
     * decides which platform transport (if any) turns it into speech. Null =
     * announcements are drained and discarded, so the ring never grows stale. */
    portico_app_announce_fn announce;
    /* Text-editing and shortcut key bindings for the ui context (ADR-0202);
     * zero = the platform's own. It also selects the devtools toggle above. */
    portico_ui_key_convention key_convention;
    /* Interaction feedback sink (ADR-0213). The app drains ui's bounded
     * feedback ring once per frame after portico_ui_end and hands each event
     * to this callback. Null = events are drained and discarded so stale
     * entries never carry into the next frame. */
    portico_app_feedback_fn feedback;
} portico_app_opts;

/* Run the application until its window closes. Returns 0 on success, non-zero
 * on platform failure (no display, GPU initialisation failure, ...). Blocks
 * the calling thread; every callback runs on it. */
[[nodiscard]] PORTICO_APP_API int portico_app_run(const portico_app_opts *opts);

/* ================================================================== */
/*  Active Application Runtime Controls (ADR-0172)                    */
/* ================================================================== */

/* Callback posted to the application main thread via `portico_app_post`. */
typedef void (*portico_app_main_fn)(void *user);

/* Request the active application window to close cleanly. */
PORTICO_APP_API void portico_app_quit(void);

/* Request one more frame at the display's active animation cadence. */
PORTICO_APP_API void portico_app_request_frame(void);

/* Thread-safe: post `fn(user)` to run on the application main thread.
 * Same ownership as portico_window_post_to_main_thread. Returns 0 for
 * exactly one invocation, including at shutdown, or -1 on rejection. */
[[nodiscard]] PORTICO_APP_API int portico_app_post(portico_app_main_fn fn, void *user);

/* Query the active application window's logical size. Returns false outside
 * an active run. */
PORTICO_APP_API bool portico_app_get_geometry(int32_t *out_width, int32_t *out_height);

/* Toggle runtime DevTools on the active application (ADR-0195). No-op when
 * DevTools are compiled out or disabled for the run. */
PORTICO_APP_API void portico_app_toggle_devtools(void);

/* Whether the active application currently resolves to the dark scheme: true
 * when forced dark, otherwise the live system preference (no preference reads
 * as dark). Hosts that paint their own palette poll this each frame to follow
 * desktop light/dark switches without a second watcher; it is a field read.
 * Returns the system default when no application loop is active. */
PORTICO_APP_API bool portico_app_prefers_dark(void);

/* ================================================================== */
/*  Headless Application Session                                      */
/* ================================================================== */

typedef struct portico_app_headless portico_app_headless;

typedef struct portico_app_headless_opts {
    portico_app_opts app; /* application options (callbacks, size, theme, devtools) */
    float scale;          /* device-pixel ratio (<= 0 = 1.0)                       */
    bool gpu;             /* false = CPU canvas; true = Vulkan offscreen           */
} portico_app_headless_opts;

/* Create and start a headless application session for `opts` without opening
 * an OS window or connecting to a display server. */
[[nodiscard]] PORTICO_APP_API optics_gfx_result
portico_app_headless_create(const portico_app_headless_opts *opts, portico_app_headless **out);

/* Stop and destroy a headless application session. Safe to call with nullptr. */
PORTICO_APP_API void portico_app_headless_destroy(portico_app_headless *session);

/* Advance the headless application by one deterministic frame of `dt_seconds`
 * (<= 0 uses 1/60 s), keeping active-application runtime controls bound. */
[[nodiscard]] PORTICO_APP_API optics_gfx_result
portico_app_headless_step(portico_app_headless *session, float dt_seconds);

/* Borrow the underlying headless window session for event injection, pixel
 * readback, close/frame queries, and semantic accessibility tree walks. */
[[nodiscard]] PORTICO_APP_API portico_render_headless *
portico_app_headless_window(portico_app_headless *session);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_APP_H */
