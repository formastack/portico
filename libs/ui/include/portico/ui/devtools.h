/*
 * ui/devtools.h — runtime in-process DevTools (ADR-0195).
 *
 * An in-process instrument built from ordinary ui widgets: it lays out, draws
 * and damages through the same engine it measures. It is headless by design —
 * ui has no windowing dependency and binds NO toggle shortcut. The host decides
 * when `state->open` flips (libportico_app binds Ctrl+Shift+I on Linux/Windows
 * and Cmd+Option+I on macOS) and feeds host-owned metrics.
 *
 * Compile-time gating (ADR-0195): controlled by PORTICO_DEVTOOLS_ENABLED (set
 * by Meson's `-Ddevtools=auto|enabled|disabled` option; auto = enabled in debug
 * builds, disabled in release builds). When disabled, every entrypoint resolves
 * to a zero-cost inline no-op so release binaries carry zero DevTools code.
 *
 * Visual overlays (selection box/paint-rect, layout bounds, damage rects) are
 * painted outside the UI node tree — either baked into the immutable snapshot
 * display list after portico_ui_end or drawn via portico_ui_devtools_paint_overlay
 * — so they add zero UI nodes and perturb zero UI damage.
 */

#ifndef PORTICO_UI_DEVTOOLS_H
#define PORTICO_UI_DEVTOOLS_H

#include <optics/gfx/canvas.h>
#include <portico/ui.h>

#ifndef PORTICO_DEVTOOLS_ENABLED
#define PORTICO_DEVTOOLS_ENABLED 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum portico_ui_devtools_panel : uint32_t {
    PORTICO_UI_DEVTOOLS_ELEMENTS = 0,
    PORTICO_UI_DEVTOOLS_RENDERING,
    PORTICO_UI_DEVTOOLS_FRAME,
    PORTICO_UI_DEVTOOLS_INPUT_A11Y,
    PORTICO_UI_DEVTOOLS_PANEL_COUNT,
} portico_ui_devtools_panel;

/* Docking placement (ADR-0195). RIGHT and BOTTOM reserve viewport space on
 * the application root so DevTools never occludes the UI; OVERLAY floats over
 * the right edge with a drop shadow to preserve exact application dimensions. */
typedef enum portico_ui_devtools_dock : uint32_t {
    PORTICO_UI_DEVTOOLS_DOCK_RIGHT = 0,
    PORTICO_UI_DEVTOOLS_DOCK_BOTTOM = 1,
    PORTICO_UI_DEVTOOLS_DOCK_OVERLAY = 2,
    PORTICO_UI_DEVTOOLS_DOCK_COUNT,
} portico_ui_devtools_dock;

typedef enum portico_ui_devtools_overlay_flags : uint32_t {
    PORTICO_UI_DEVTOOLS_OVERLAY_NONE = 0,
    PORTICO_UI_DEVTOOLS_OVERLAY_SELECTION = 1u << 0,
    PORTICO_UI_DEVTOOLS_OVERLAY_LAYOUT_BOUNDS = 1u << 1,
    PORTICO_UI_DEVTOOLS_OVERLAY_DAMAGE = 1u << 2,
} portico_ui_devtools_overlay_flags;

#define PORTICO_UI_DEVTOOLS_MAX_ROWS 128 /* Elements tree rows shown per frame */
#define PORTICO_UI_DEVTOOLS_MAX_COLLAPSED 32
#define PORTICO_UI_DEVTOOLS_HISTORY_LEN 32
#define PORTICO_UI_DEVTOOLS_KEY_TRACE_LEN 8
#define PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN 4
#define PORTICO_UI_DEVTOOLS_ANNOUNCE_TEXT_MAX 96

typedef struct portico_ui_devtools_key_trace {
    int key;
    uint32_t mods;
    uint64_t generation;
    bool repeat;
} portico_ui_devtools_key_trace;

typedef struct portico_ui_devtools_announce_entry {
    portico_ui_announcement_priority priority;
    char text[PORTICO_UI_DEVTOOLS_ANNOUNCE_TEXT_MAX];
} portico_ui_devtools_announce_entry;

/* Caller-owned value state. Zero-initialize with `{}`; upgrading DevTools
 * fields never requires changing call sites. */
typedef struct portico_ui_devtools_state {
    bool open;
    bool picking;
    portico_ui_id selected;
    portico_ui_devtools_panel panel;
    portico_ui_devtools_dock dock;
    float dock_size; /* logical px; 0 = default (420 right/overlay, 280 bottom) */
    bool resizing;
    float resize_start_cursor;
    float resize_start_size;
    uint32_t overlays;     /* bitmask of portico_ui_devtools_overlay_flags */
    float split_size;      /* Elements tree pane extent in logical px; 0 = default */
    portico_ui_id root_id; /* internal: DevTools subtree root id */

    /* Elements tree nodes the user collapsed (everything else is expanded).
     * When full, the oldest entry is forgotten (that node re-expands). */
    portico_ui_id collapsed[PORTICO_UI_DEVTOOLS_MAX_COLLAPSED];
    uint32_t collapsed_count;

    /* Rolling CPU frame-time history (ms) for the Frame panel. */
    float cpu_history[PORTICO_UI_DEVTOOLS_HISTORY_LEN];
    uint32_t cpu_history_head;
    uint32_t cpu_history_count;

    /* Recent key-press trace for the Input & A11y panel. */
    portico_ui_devtools_key_trace key_trace[PORTICO_UI_DEVTOOLS_KEY_TRACE_LEN];
    uint32_t key_trace_head;
    uint32_t key_trace_count;

    /* Recent live-region announcements drained by the host (ADR-0191/0195). */
    portico_ui_devtools_announce_entry announcements[PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN];
    uint32_t announce_head;
    uint32_t announce_count;

    /* Last-frame damage snapshot for zero-damage visual overlay painting. */
    optics_gfx_rect last_damage[PORTICO_UI_DAMAGE_RECTS_CAPACITY];
    uint32_t last_damage_count;
} portico_ui_devtools_state;

/* Host-supplied measurements. Every field is optional: 0 means "unknown" and
 * DevTools renders it as "n/a". It never invents a number. */
typedef struct portico_ui_devtools_metrics {
    float cpu_frame_ms;      /* previous build + layout, host-measured; 0 = unknown */
    float gpu_frame_ms;      /* last completed frame, 0 = unknown */
    uint32_t draw_commands;  /* last presented frame, 0 = unknown */
    uint32_t passes;         /* last presented frame, 0 = unknown */
    size_t bytes_resident;   /* host allocator attribution, 0 = unknown */
    uint32_t frame_allocs;   /* steady-state heap allocs this frame */
    bool frame_allocs_known; /* true when host instruments steady-state allocs */
    /* The damage set the host named for the frame it is presenting (the
     * result of portico_ui_damage_rects from the previous end). Optional. */
    const optics_gfx_rect *damage;
    uint32_t damage_count;
} portico_ui_devtools_metrics;

typedef struct portico_ui_devtools_opts {
    const char *id;                             /* identity seed; nullptr = "devtools" */
    portico_ui_devtools_state *state;           /* required, caller-owned */
    const portico_ui_devtools_metrics *metrics; /* optional */
    float width; /* 0 = 400 logical px (clamped on narrow viewports) */
} portico_ui_devtools_opts;

#if PORTICO_DEVTOOLS_ENABLED

/* Build the DevTools drawer for this frame. Returns true while `state->open`
 * is true. Never checks or consumes any toggle shortcut. Must be called inside
 * portico_ui_begin/portico_ui_end, after the application's own build. */
PORTICO_UI_NODISCARD PORTICO_UI_API bool portico_ui_devtools(portico_ui *ui,
                                                             const portico_ui_devtools_opts *opts);

/* Paint enabled visual overlays (selection box vs paint rect, layout bounds,
 * damage rects) directly onto `canvas`, outside the UI node tree and without
 * perturbing UI damage. Snapshot-based hosts (including libportico_app) get
 * these overlays automatically inside portico_ui_snapshot_submit; custom hosts
 * submitting directly to a canvas may call this after UI replay. */
PORTICO_UI_API void portico_ui_devtools_paint_overlay(const portico_ui *ui,
                                                      const portico_ui_devtools_state *state,
                                                      optics_gfx_canvas *canvas);

/* Record a drained live-region announcement into `state`'s bounded history ring
 * so the Input & A11y panel can display recent announcements even after the
 * host drains portico_ui_take_announcement. */
PORTICO_UI_API void
portico_ui_devtools_record_announcement(portico_ui_devtools_state *state, const char *text,
                                        portico_ui_announcement_priority priority);

#else

PORTICO_UI_NODISCARD static inline bool portico_ui_devtools(portico_ui *ui,
                                                            const portico_ui_devtools_opts *opts) {
    (void)ui;
    (void)opts;
    return false;
}

static inline void portico_ui_devtools_paint_overlay(const portico_ui *ui,
                                                     const portico_ui_devtools_state *state,
                                                     optics_gfx_canvas *canvas) {
    (void)ui;
    (void)state;
    (void)canvas;
}

static inline void
portico_ui_devtools_record_announcement(portico_ui_devtools_state *state, const char *text,
                                        portico_ui_announcement_priority priority) {
    (void)state;
    (void)text;
    (void)priority;
}

#endif /* PORTICO_DEVTOOLS_ENABLED */

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_UI_DEVTOOLS_H */
