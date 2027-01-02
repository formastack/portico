/*
 * window/state.h — host-driven window state for the active app.
 *
 * window owns the window; hosts request state changes through this API.
 * The window operated on is the one opened by the most recent
 * portico_window_run call on the calling thread ("the active window").
 *
 * All calls are thread-affine to portico_window_run and a no-op outside an
 * active app. Compositor policy is honoured: a tiling WM may ignore
 * minimize / maximize requests, and fullscreen may be deferred until
 * the user confirms. The window state observable to the host is
 * whatever the compositor actually configures.
 *
 * On backends without the underlying capability the calls degrade to
 * no-ops (no error is reported) — see ADR-0036 for the seam rationale.
 */
#ifndef PORTICO_WINDOW_STATE_H
#define PORTICO_WINDOW_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <portico/window/loop.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== */
/*  Window state                                                       */
/* ================================================================== */

/* Ownership of the window frame. NONE also covers headless and inactive
 * hosts. A client draws controls only for CLIENT outside fullscreen. */
typedef enum portico_window_decoration : uint32_t {
    PORTICO_WINDOW_DECORATION_NONE,
    PORTICO_WINDOW_DECORATION_NATIVE,
    PORTICO_WINDOW_DECORATION_CLIENT,
} portico_window_decoration;

/* One coherent snapshot of the last applied configuration. Requests do
 * not change it. Older xdg-shell versions without wm_capabilities allow
 * attempts at both operations. The compositor can still decline them. */
typedef struct portico_window_state {
    portico_window_decoration decoration;
    bool maximized;
    bool fullscreen;
    bool activated;
    bool resizing;
    bool can_minimize;
    bool can_maximize;
} portico_window_state;

/* Return the applied frame owner, state and available controls for the
 * active window. Outside a native run every field is zero. */
PORTICO_WINDOW_API portico_window_state portico_window_get_state(void);

typedef enum portico_window_resize_edge : uint32_t {
    PORTICO_WINDOW_RESIZE_TOP = 1,
    PORTICO_WINDOW_RESIZE_BOTTOM = 2,
    PORTICO_WINDOW_RESIZE_LEFT = 4,
    PORTICO_WINDOW_RESIZE_TOP_LEFT = 5,
    PORTICO_WINDOW_RESIZE_BOTTOM_LEFT = 6,
    PORTICO_WINDOW_RESIZE_RIGHT = 8,
    PORTICO_WINDOW_RESIZE_TOP_RIGHT = 9,
    PORTICO_WINDOW_RESIZE_BOTTOM_RIGHT = 10,
} portico_window_resize_edge;

/* Applied at the same configure boundary as portico_window_state. Edge
 * masks use the four cardinal portico_window_resize_edge bits. Tiling
 * describes adjacency, only constrained edges prohibit a resize. */
typedef struct portico_window_frame_hints {
    uint8_t tiled;
    uint8_t constrained;
    bool suspended;
    bool can_fullscreen;
    bool can_show_window_menu;
} portico_window_frame_hints;

/* Return the active window's applied edge, suspension and control hints. */
PORTICO_WINDOW_API portico_window_frame_hints portico_window_get_frame_hints(void);

/* Client-owned caption in surface-local logical pixels (ADR-0007). Each drag
 * rectangle must exclude interactive content. A zero-size maximize rectangle
 * disables the Win32 Snap Layouts target (ignored on other platforms where the
 * client button handles clicks directly). resize_border <= 0 selects the
 * platform default (system frame metrics on Win32, 6.0 logical px on Wayland).
 * The platform copies the data before returning. */
typedef struct portico_window_set_caption_regions_opts {
    const portico_window_rect *drag;
    size_t drag_count;
    portico_window_rect maximize;
    float resize_border;
} portico_window_set_caption_regions_opts;

/* Publish the painted caption geometry on each build, or pass nullptr to
 * clear it and opt out of framework-managed caption gestures. Both Win32 and
 * Wayland handle resize borders, drag-to-move, double-click maximize, and
 * secondary-click window menu natively when regions are published. On Win32,
 * a non-client click in the maximize region triggers a system command and is
 * consumed; keep keyboard activation in the client. */
PORTICO_WINDOW_API void
portico_window_set_caption_regions(const portico_window_set_caption_regions_opts *opts);

/* Only during a secondary pointer press, in surface-local logical pixels.
 * Returns true if a request was sent. */
PORTICO_WINDOW_API bool portico_window_show_window_menu(int32_t x, int32_t y);

/* Start a client-frame resize on a primary pointer press. Native frames
 * handle their own edges. No effect outside an eligible pointer grab. */
PORTICO_WINDOW_API void portico_window_start_resize(portico_window_resize_edge edge);

/* Minimize (iconify) the active window. */
PORTICO_WINDOW_API void portico_window_minimize(void);

/* Ask the compositor to maximise the active window. */
PORTICO_WINDOW_API void portico_window_maximize(void);

/* Ask the compositor to un-maximise the active window. */
PORTICO_WINDOW_API void portico_window_unmaximize(void);

/* Enter fullscreen on the output the active window is currently on. */
PORTICO_WINDOW_API void portico_window_fullscreen(void);

/* Leave fullscreen. Restores the prior floating geometry. */
PORTICO_WINDOW_API void portico_window_unfullscreen(void);

/* Restore the window from minimised / maximised state (when allowed).
 * Equivalent to calling unmaximize + unfullscreen; provided as a
 * convenience for window menu items. */
PORTICO_WINDOW_API void portico_window_restore(void);

/* Request keyboard focus (raise / activate). Subject to compositor
 * policy; most compositors restrict focus stealing without a user
 * activation token. */
PORTICO_WINDOW_API void portico_window_focus(void);

/* Request the compositor to close the active window. portico_window_run
 * returns as if the user had clicked the close button. */
PORTICO_WINDOW_API void portico_window_close(void);

/* Request the compositor / window manager to start an interactive move
 * of the active window (e.g. initiated by a pointer drag on a custom
 * title bar or tab bar in client-side decoration mode).
 *
 * On Wayland, this issues an xdg_toplevel.move request using the seat and
 * serial of the current pointer interaction. On backends without
 * interactive move support, this call is a safe no-op. */
PORTICO_WINDOW_API void portico_window_start_move(void);

/* Update the active window's title (UTF-8). No-op when no window is active or
 * when `title` is nullptr. */
PORTICO_WINDOW_API void portico_window_set_title(const char *title);

/* ================================================================== */
/*  Size hints                                                         */
/* ================================================================== */

/* Configure the minimum and maximum logical window size the compositor
 * should respect. Pass 0 to clear the respective bound. Compositors
 * combine these with their own constraints (display size, layout, …). */
typedef struct portico_window_set_min_size_opts {
    int32_t width;
    int32_t height;
} portico_window_set_min_size_opts;

typedef struct portico_window_set_max_size_opts {
    int32_t width;
    int32_t height;
} portico_window_set_max_size_opts;

PORTICO_WINDOW_API void portico_window_set_min_size(const portico_window_set_min_size_opts *opts);
PORTICO_WINDOW_API void portico_window_set_max_size(const portico_window_set_max_size_opts *opts);

/* ================================================================== */
/*  Queries                                                            */
/* ================================================================== */

/* Snapshot of the active window's logical geometry. Out params are
 * optional (pass nullptr to skip). Returns false when no app is active. */
PORTICO_WINDOW_API bool portico_window_get_geometry(int32_t *out_width, int32_t *out_height);

/* Query the active window's borrowed native surface handles on the window
 * event thread (ADR-0008). Handles remain valid only while the current native
 * portico_window_run session is live and attached. Returns false outside an
 * active native run, in headless sessions, or when out is nullptr. */
[[nodiscard]] PORTICO_WINDOW_API bool
portico_window_get_native_surface(portico_window_surface *out);

/* Query the user's preferred system locale as a NUL-terminated BCP-47 tag
 * (e.g. "zh-CN", "en-US").
 *
 * Returns the number of bytes written (excluding the NUL terminator), or 0
 * when no locale is discoverable or `out_buf` is nullptr / `out_cap` < 2.
 * Linux reads LC_ALL / LC_MESSAGES / LANGUAGE / LANG; Win32 queries
 * GetUserDefaultLocaleName; macOS queries NSLocale.preferredLanguages. */
PORTICO_WINDOW_API size_t portico_window_query_system_locale(char *out_buf, size_t out_cap);

/* Submit a launcher-provided token to the active window on the event thread.
 * True means submitted, not that the compositor granted focus. Returns false
 * without a window, a non-empty token, or protocol support. */
PORTICO_WINDOW_API bool portico_window_activate_with_token(const char *token);

/* Request a window activation token (xdg-activation-v1 on Wayland) to pass
 * to an external or child process for seamless focus handoff.
 * Returns 0 on success with NUL-terminated token written into out_buf,
 * or -1 if unsupported, inactive, or creation fails. */
typedef struct portico_window_create_activation_token_opts {
    const char *app_id;
    char *out_buf;
    size_t out_cap;
} portico_window_create_activation_token_opts;

[[nodiscard]] PORTICO_WINDOW_API int
portico_window_create_activation_token(const portico_window_create_activation_token_opts *opts);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_STATE_H */
