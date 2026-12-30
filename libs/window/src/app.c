/* app.c — portico_window_run dispatcher.
 *
 * Exactly one platform backend is compiled into libportico_window, selected at meson
 * configure time (ADR-0044). portico_window_run forwards to that backend.
 *
 * If PORTICO_WINDOW_BUILD_NO_BACKEND is defined at compile time, portico_window_run
 * returns a non-zero code immediately. This lets platform-less CI builds
 * link against libportico_window for header / bindgen purposes.
 */

#include <portico/window/loop.h>
#include <portico/window/state.h>

#include "input/event_internal.h"
#include "platform_internal.h"
#include "platform_wakeup.h"

#if (defined(PORTICO_WINDOW_BACKEND_WAYLAND) + defined(PORTICO_WINDOW_BACKEND_WIN32) +             \
     defined(PORTICO_WINDOW_BACKEND_COCOA) + defined(PORTICO_WINDOW_BACKEND_ANDROID) +             \
     defined(PORTICO_WINDOW_BUILD_NO_BACKEND)) != 1
#error "Select exactly one window backend or the headless shell"
#endif

#if !defined(PORTICO_WINDOW_BACKEND_WAYLAND)
PORTICO_WINDOW_API portico_window_frame_hints portico_window_get_frame_hints(void) {
    return (portico_window_frame_hints){
        .can_fullscreen = portico_window_get_state().decoration == PORTICO_WINDOW_DECORATION_NATIVE,
    };
}

PORTICO_WINDOW_API bool portico_window_show_window_menu(int32_t x, int32_t y) {
    (void)x;
    (void)y;
    return false;
}

PORTICO_WINDOW_API void portico_window_start_resize(portico_window_resize_edge edge) {
    (void)edge;
}

PORTICO_WINDOW_API int
portico_window_create_activation_token(const portico_window_create_activation_token_opts *opts) {
    (void)opts;
    return -1;
}

PORTICO_WINDOW_API bool portico_window_activate_with_token(const char *token) {
    (void)token;
    return false;
}
#endif

PORTICO_WINDOW_API void portico_window_request_animation_frame(void) {
    if (portico_window_headless__active()) {
        portico_window_headless__request_animation_frame();
        return;
    }
#if defined(PORTICO_WINDOW_BACKEND_WAYLAND)
    portico_window_request_animation_frame_wayland();
#elif defined(PORTICO_WINDOW_BACKEND_WIN32)
    portico_window_request_animation_frame_win32();
#elif defined(PORTICO_WINDOW_BACKEND_COCOA)
    portico_window_request_animation_frame_cocoa();
#elif defined(PORTICO_WINDOW_BACKEND_ANDROID)
    portico_window_request_animation_frame_android();
#endif
}

PORTICO_WINDOW_API void portico_window_schedule_wake_ms(uint32_t delay_ms) {
    if (portico_window_headless__active()) {
        portico_window_headless__schedule_wake_ms(delay_ms);
        return;
    }
#if defined(PORTICO_WINDOW_BACKEND_WAYLAND)
    portico_window_schedule_wake_ms_wayland(delay_ms);
#elif defined(PORTICO_WINDOW_BACKEND_WIN32)
    portico_window_schedule_wake_ms_win32(delay_ms);
#elif defined(PORTICO_WINDOW_BACKEND_COCOA)
    portico_window_schedule_wake_ms_cocoa(delay_ms);
#elif defined(PORTICO_WINDOW_BACKEND_ANDROID)
    portico_window_schedule_wake_ms_android(delay_ms);
#else
    (void)delay_ms;
#endif
}

PORTICO_WINDOW_API void portico_window_record_mark_static(void) {
    if (portico_window_headless__active()) {
        portico_window_headless__record_mark_static();
        return;
    }
#if defined(PORTICO_WINDOW_BACKEND_WAYLAND)
    portico_window_record_mark_static_wayland();
#elif defined(PORTICO_WINDOW_BACKEND_WIN32)
    portico_window_record_mark_static_win32();
#elif defined(PORTICO_WINDOW_BACKEND_COCOA)
    portico_window_record_mark_static_cocoa();
#elif defined(PORTICO_WINDOW_BACKEND_ANDROID)
    portico_window_record_mark_static_android();
#endif
}

optics_gfx_display_list *portico_window_record_host_canvas(const portico_window_opts *cfg,
                                                           float scale) {
    if (!cfg || !cfg->record)
        return nullptr;
    optics_gfx_encoder *enc = nullptr;
    if (optics_gfx_encoder_create(&(optics_gfx_encoder_desc){}, &enc) != OPTICS_GFX_OK)
        return nullptr;
    cfg->record(enc, scale, cfg->user);
    optics_gfx_display_list *list = nullptr;
    (void)optics_gfx_encoder_finish(enc, &list);
    optics_gfx_encoder_destroy(enc);
    return list;
}

PORTICO_WINDOW_API void portico_window_request_frame_skip_render(void) {
    if (portico_window_headless__active()) {
        portico_window_headless__request_frame_skip_render();
        return;
    }
#if defined(PORTICO_WINDOW_BACKEND_WAYLAND)
    portico_window_request_frame_skip_render_wayland();
#elif defined(PORTICO_WINDOW_BACKEND_WIN32)
    portico_window_request_frame_skip_render_win32();
#elif defined(PORTICO_WINDOW_BACKEND_COCOA)
    portico_window_request_frame_skip_render_cocoa();
#elif defined(PORTICO_WINDOW_BACKEND_ANDROID)
    portico_window_request_frame_skip_render_android();
#endif
}

PORTICO_WINDOW_API int portico_window_post_to_main_thread(portico_window_main_thread_fn fn,
                                                          void *user) {
    if (portico_window_headless__post_to_main_thread(fn, user) == 0)
        return 0;
#if defined(PORTICO_WINDOW_BUILD_NO_BACKEND)
    return -1;
#else
    /* The backend wakeup seam (platform_wakeup.h) IS the delivery
     * mechanism: each backend registers a thread-safe kick that makes its
     * event-loop wait return, and drains the shared FIFO on the loop
     * thread. See window/loop.h for the public contract. */
    return portico_window_platform_wakeup_post(fn, user);
#endif
}

PORTICO_WINDOW_API int portico_window_run(const portico_window_opts *cfg) {
    /* The host canvas and the UI host are independently optional. */
    if (!cfg) {
        return 1;
    }
#if defined(PORTICO_WINDOW_BACKEND_ANDROID)
    /* The glue looper has to acknowledge lifecycle callbacks even if the
     * process already has a window. Android owns its seam after admission. */
    return portico_window_run_android(cfg);
#elif defined(PORTICO_WINDOW_BACKEND_WAYLAND) || defined(PORTICO_WINDOW_BACKEND_WIN32) ||          \
    defined(PORTICO_WINDOW_BACKEND_COCOA)
    /* Install the pre-fold event seam (ADR-0107) for the whole run; the
     * active backend routes every reified event through it. */
    portico_window__event_seam_configure(cfg->on_event, cfg->user);
#if defined(PORTICO_WINDOW_BACKEND_WAYLAND)
    int rc = portico_window_run_wayland(cfg);
#elif defined(PORTICO_WINDOW_BACKEND_WIN32)
    int rc = portico_window_run_win32(cfg);
#else
    int rc = portico_window_run_cocoa(cfg);
#endif
    portico_window__event_seam_clear();
    return rc;
#else
    return 2; /* PORTICO_WINDOW_BUILD_NO_BACKEND */
#endif
}

#if !defined(PORTICO_WINDOW_BACKEND_WAYLAND) && !defined(PORTICO_WINDOW_BACKEND_WIN32) &&          \
    !defined(PORTICO_WINDOW_BACKEND_COCOA)
#include <portico/window/dnd.h>

/* The linkable shell and Android keep the same public control surface (ADR-0044). */
PORTICO_WINDOW_API void portico_window_minimize(void) {}
PORTICO_WINDOW_API void portico_window_maximize(void) {}
PORTICO_WINDOW_API void portico_window_unmaximize(void) {}
PORTICO_WINDOW_API void portico_window_fullscreen(void) {}
PORTICO_WINDOW_API void portico_window_unfullscreen(void) {}
PORTICO_WINDOW_API void portico_window_restore(void) {}
PORTICO_WINDOW_API void portico_window_focus(void) {}
PORTICO_WINDOW_API void portico_window_start_move(void) {}

PORTICO_WINDOW_API void portico_window_set_title(const char *title) {
    (void)title;
}

PORTICO_WINDOW_API void portico_window_set_min_size(const portico_window_set_min_size_opts *opts) {
    (void)opts;
}

PORTICO_WINDOW_API void portico_window_set_max_size(const portico_window_set_max_size_opts *opts) {
    (void)opts;
}

PORTICO_WINDOW_API int portico_window_dnd_start(const portico_window_dnd_source *source) {
    (void)source;
    return -1;
}

PORTICO_WINDOW_API bool portico_window_dnd_is_active(void) {
    return false;
}

PORTICO_WINDOW_API void portico_window_dnd_cancel(void) {}

#ifndef PORTICO_WINDOW_BACKEND_ANDROID
PORTICO_WINDOW_API void portico_window_close(void) {
    if (portico_window_headless__active())
        portico_window_headless__close();
}

PORTICO_WINDOW_API portico_window_state portico_window_get_state(void) {
    return (portico_window_state){};
}

PORTICO_WINDOW_API bool portico_window_get_geometry(int32_t *out_width, int32_t *out_height) {
    return portico_window_headless__get_geometry(out_width, out_height);
}
#endif
#endif
