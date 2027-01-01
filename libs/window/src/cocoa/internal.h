/* AppKit objects owned by a single native window run. */
#ifndef PORTICO_WINDOW_COCOA_INTERNAL_H
#define PORTICO_WINDOW_COCOA_INTERNAL_H

#import <Carbon/Carbon.h> /* kVK_* key codes only: pins the shared keymap */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>

#include "a11y/a11y_prefs_internal.h"
#include "frame/display_pacer.h"

#include "frame/output.h"
#include "input/cursor_internal.h"
#include "input/drag.h"
#include "input/platform_input.h"
#include "input/platform_keymap.h"
#include "input/platform_text.h"
#include "platform_internal.h"
#include "platform_wakeup.h"
#include "theme_watch_internal.h"
#include "ui_host.h"

#include <portico/window/a11y.h>
#include <portico/window/a11y_prefs.h>
#include <portico/window/cursor.h>
#include <portico/window/state.h>
#include <portico/window/theme.h>

#include <dispatch/dispatch.h>
#include <float.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/*  Platform state                                                       */
/* ------------------------------------------------------------------ */

static const portico_window_drag_actions cocoa_drag_actions = {
    .copy = NSDragOperationCopy,
    .move = NSDragOperationMove,
    .link = NSDragOperationLink,
};

@class PorticoWindowView;

/* One ObjC object owns all per-app state. Using an NSObject (not a C struct
 * of ObjC pointers) keeps every NS reference ARC-managed; the C POD fields
 * live in @public ivars so the code stays shaped like wayland/run.c. */
@interface PorticoWindowPlatform : NSObject {
  @public
    NSWindow *window;
    PorticoWindowView *view;
    id win_delegate; /* PorticoWindowDelegate *, kept opaque to dodge the cycle */

    const portico_window_ui_host *ui; /* live UI host; null before start / after teardown */
    portico_window_ui_frame ui_frame; /* report of the most recent UI frame */

    int width, height;   /* window content size in *logical* pixels      */
    float scale;         /* current backing scale (device px per point)  */
    float pending_scale; /* last reported backingScaleFactor, 0 = none */

    int min_w, min_h; /* size hints last sent to the window            */
    int max_w, max_h; /* 0 = no limit                                   */

    bool running;
    bool resized;                   /* size or scale changed -> resize swap  */
    bool animation_frame_requested; /* host asked for active-rate follow-up */
    int64_t wake_deadline_ns;       /* earliest host-scheduled wake deadline; 0 = none */
    bool record_static;             /* host declared this frame's canvas static */
    bool frame_skip_render;         /* host asked to skip rendering but keep the active cadence */
    int64_t refresh_ns;             /* learned display period; 0 = unknown   */
    bool theme_watching;
    bool a11y_prefs_watching;
    bool a11y_running;

    bool cursor_inside;
    bool pointer_locked;
    NSCursor *transparent_cursor;

    NSString *pending_paste; /* clipboard text awaiting async portico_ui_paste     */

    /* Drag-and-drop state (ADR-0086) */
    portico_window_drag drag_source;
    bool drag_active, drag_inside;

    /* Decoupled Presentation Engine (ADR-0124) */
    _Atomic(portico_window_result) presenter_result;
    pthread_t present_thread;
    dispatch_semaphore_t present_sem;
    _Atomic(bool) presenter_running;
    bool has_presenter_thread;

    portico_window_accum acc;
}
@end

@interface PorticoWindowView : NSView <NSTextInputClient, NSDraggingDestination, NSDraggingSource> {
  @public
    /* Owned by portico_window_run_cocoa for the whole view lifetime; the view is
     * torn down first, so a weak back-pointer is safe. */
    __unsafe_unretained PorticoWindowPlatform *_platform;
    NSString *_marked_text;         /* live IME composition, nil when none          */
    NSRange _selected_in_marked;    /* caret/selection inside _marked_text     */
    bool _ime_delivered_this_event; /* insertText/setMarkedText fired during
                                     * the current keyDown: dispatch         */
}
- (instancetype)initWithFrame:(NSRect)frame platform:(PorticoWindowPlatform *)pl;
- (void)porticoUpdateMetalLayer;
@end

@interface PorticoWindowDelegate : NSObject <NSWindowDelegate> {
  @public
    __unsafe_unretained PorticoWindowPlatform *_platform;
}
- (instancetype)initWithPlatform:(PorticoWindowPlatform *)pl;
@end

typedef struct cocoa_present_context {
    PorticoWindowPlatform *pl;
    const portico_window_opts *cfg;
} cocoa_present_context;

PorticoWindowPlatform *cocoa_active_platform(void);
void cocoa_cursor_begin(PorticoWindowPlatform *pl);
void cocoa_apply_cursor(cursor_selection selected);
int64_t cocoa_query_refresh_ns(NSWindow *window);
void cocoa_wakeup_kick(void *user);
void *cocoa_presenter_thread_main(void *arg);

#endif /* PORTICO_WINDOW_COCOA_INTERNAL_H */
