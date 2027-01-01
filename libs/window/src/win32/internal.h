/* Private Win32 state and callbacks shared with the event loop. */
#ifndef PORTICO_WINDOW_WIN32_INTERNAL_H
#define PORTICO_WINDOW_WIN32_INTERNAL_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 /* Windows 10: PerMonitorV2 DPI, GetDpiForWindow, … */
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

/* meson supplies -DPORTICO_WINDOW_BUILDING=1 (window_c_args) so PORTICO_WINDOW_API
 * spells dllexport; define it here as well for standalone compilation. */
#ifndef PORTICO_WINDOW_BUILDING
#define PORTICO_WINDOW_BUILDING 1
#endif

#include "a11y/a11y_internal.h"
#include "a11y/a11y_prefs_internal.h"
#include "fd_observe.h"
#include "frame/display_pacer.h"

#include "frame/output.h"
#include "input/cursor_internal.h"
#include "input/platform_input.h"
#include "input/platform_keymap.h"
#include "input/platform_text.h"
#include "platform_internal.h"
#include "platform_wakeup.h"
#include "theme_watch_internal.h"
#include "ui_host.h"
#include "win32/frame.h"

#include <portico/window/a11y.h>
#include <portico/window/a11y_prefs.h>
#include <portico/window/cursor.h>
#include <portico/window/dnd.h>
#include <portico/window/state.h>
#include <portico/window/theme.h>

/* clang-format off */
/* windows.h MUST precede imm.h, ole2.h, and shellapi.h:
 * imm.h uses the base handle macros (DECLARE_HANDLE, HKL, UINT, DWORD,
 * POINT, RECT) without defining them. MinGW-w64 headers tolerate the
 * reverse order by accident; zig cc's bundled MinGW headers do not. */
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <imm.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
/* clang-format on */

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Internal seam with win32/theme.c: called from the WndProc on
 * WM_SETTINGCHANGE. Runs on the loop thread, so the watcher callback is
 * invoked directly (theme.h's main-thread delivery guarantee) without
 * detouring through the wakeup seam. */
void portico_window_theme_win32__notify_setting_change(void);

/* Internal seam with win32/a11y_prefs.c: same delivery as above, for the
 * accessibility preference set (reduced motion / high contrast / text
 * scale). Declared in a11y_prefs_internal.h when _WIN32 is defined; this
 * forward declaration keeps the WndProc's call site self-describing. */
void portico_window_a11y_prefs_win32__notify_setting_change(void);

/* The same table drives native hit tests and explicit resize requests. */
int w32_resize_hit(portico_window_resize_edge edge);

#define PORTICO_WINDOW_WNDCLASS_NAME L"portico_window_window"

/* ------------------------------------------------------------------ */
/*  Platform state                                                     */
/* ------------------------------------------------------------------ */

/* Owned by the current mouse press callback. A native gesture must start
 * after folding that press and before accepting another input message. */
typedef struct w32_caption_press {
    UINT message;
    int hit;
    LPARAM screen_point;
} w32_caption_press;

typedef struct w32_platform {
    HINSTANCE hinstance;
    HWND hwnd;
    HANDLE wake_event;
    bool ole_initialized;
    bool drop_registered;

    int width, height; /* client size in *logical* pixels              */
    int min_w, min_h;  /* size hints (logical); 0 = unset              */
    int max_w, max_h;
    float scale;                        /* device pixels per logical pixel (dpi / 96) */
    uint32_t pixel_width, pixel_height; /* exact extent matching the logical size */

    bool client_frame, resizing, maximize_hover;
    UINT maximize_command; /* captured caption press, zero once cancelled or released */
    w32_caption_press *caption_press;
    w32_frame frame;
    bool running;
    bool resized;                     /* size or scale changed -> resize swapchain */
    bool minimized;                   /* SIZE_MINIMIZED: no valid render target    */
    bool force_paint;                 /* WM_PAINT asked for a real frame      */
    bool animation_frame_requested;   /* host asked for active-rate follow-up */
    int64_t wake_deadline_ns;         /* earliest host-scheduled wake deadline; 0 = none */
    bool record_static;               /* host declared this frame's canvas static */
    bool frame_skip_render;           /* host asked to skip rendering but keep the active cadence */
    int64_t refresh_ns;               /* learned display period; 0 = unknown   */
    bool theme_watching;              /* backend theme watch registered       */
    bool a11y_prefs_watching;         /* backend a11y-pref watch registered   */
    bool a11y_running;                /* a11y bridge initialised (inert stub) */
    const portico_window_ui_host *ui; /* live UI host; null before start / after teardown */
    portico_window_ui_frame ui_frame; /* report of the most recent UI frame */

    bool cursor_inside;        /* pointer currently over the client area */
    bool tracking_leave;       /* TrackMouseEvent(TME_LEAVE) armed       */
    bool pointer_locked;       /* Raw Input relative pointer lock active */
    unsigned captured_buttons; /* native mouse chord before host interception */

    /* Fullscreen: style/placement saved on entry, restored on exit. */
    bool fullscreen;
    DWORD saved_style;
    DWORD saved_ex_style;
    WINDOWPLACEMENT saved_placement;

    /* IME (IMM32). The design keeps the whole composition in portico_window_accum so a
     * future TSF bridge can replace the message handlers without touching
     * the frame loop. */
    bool ime_composing;
    uint32_t pending_high_surrogate; /* carried UTF-16 lead surrogate, 0 = none */

    /* Drag-and-drop state (ADR-0086) */
    bool drag_active, drag_cancelled, drag_inside;

    /* Decoupled Presentation Engine (ADR-0124) */
    _Atomic(portico_window_result) presenter_result;
    HANDLE present_thread;
    HANDLE present_event;
    _Atomic(bool) presenter_running;
    bool has_presenter_thread;

    portico_window_accum acc;
} w32_platform;

typedef struct w32_drop_target_impl {
    IDropTarget target;
    LONG ref_count;
    w32_platform *pl;
} w32_drop_target_impl;

typedef struct w32_present_context {
    w32_platform *pl;
    const portico_window_opts *cfg;
} w32_present_context;

w32_platform *w32_active_platform(void);
int64_t w32_query_refresh_ns(HWND hwnd);
void w32_sync_client(w32_platform *pl, HWND hwnd);
LRESULT CALLBACK w32_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
void w32_ime_update_position(w32_platform *pl);
void w32_cursor_begin(void);
HCURSOR w32_current_cursor(cursor_selection selected, float scale);
void w32_apply_cursor(cursor_selection selected);
w32_drop_target_impl w32_drop_target(w32_platform *pl);
void w32_wakeup_kick(void *user);
DWORD WINAPI win32_presenter_thread_main(LPVOID arg);

#endif /* PORTICO_WINDOW_WIN32_INTERNAL_H */
