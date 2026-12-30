#include <portico/render.h>
/* host_binding.h — the ui ↔ portico_render_host binding, without the window.
 *
 * portico_app_run is this binding handed to portico_render_run. Keeping the binding
 * separate from the run call is what lets tests drive the whole seam
 * headlessly: start, frames, snapshots, deliveries and teardown, with no
 * compositor. */
#ifndef PORTICO_APP_HOST_BINDING_H
#define PORTICO_APP_HOST_BINDING_H

#include <portico/app.h>
#include <portico/ui/devtools.h>
#include <portico/window/host.h>

typedef struct ap_app {
    const portico_app_opts *opts;
    portico_ui *ui;
    optics_gfx_device *device;
    portico_window_ui_services services;
    bool dark;          /* the scheme the theme currently follows       */
    bool high_contrast; /* the raised-contrast variant is applied       */
    bool app_started;   /* opts->start ran (or was absent) successfully */

#if PORTICO_DEVTOOLS_ENABLED
    /* Runtime DevTools (ADR-0195). Host-owned state, fed by the damage query
     * the window already asks for and the shell's own build timing, and
     * rendered after the application's build. */
    bool devtools_active;
    portico_ui_devtools_state devtools;
    optics_gfx_rect devtools_damage[PORTICO_UI_DAMAGE_RECTS_CAPACITY];
    uint32_t devtools_damage_count;
    bool devtools_damage_known;
    /* Wall time of the previous ui build (begin through end), measured on
     * portico_window_now_ns; 0 until one frame has run. */
    float devtools_cpu_frame_ms;
#endif
} ap_app;

/* Initialise `app` for `opts` and return the host table bound to it. Both
 * must outlive every call made through the table. */
[[nodiscard]] portico_render_host portico_app__bind(ap_app *app, const portico_app_opts *opts);

#endif /* PORTICO_APP_HOST_BINDING_H */
