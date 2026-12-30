/* ui_host.h — null-safe calls into the UI host (window/host.h).
 *
 * Every backend reaches the UI layer through these and nothing else, so a
 * missing host (`portico_window_opts.ui == nullptr`) or a missing entry behaves the
 * same on Wayland, Win32 and Cocoa: a no-op with a neutral result. */
#ifndef PORTICO_WINDOW_UI_HOST_H
#define PORTICO_WINDOW_UI_HOST_H

#include <portico/window/host.h>

static inline bool portico_window__ui_start(const portico_window_ui_host *ui,
                                            const portico_window_ui_start_info *info) {
    return !ui || !ui->start || ui->start(ui->user, info);
}
static inline void portico_window__ui_stop(const portico_window_ui_host *ui) {
    if (ui && ui->stop)
        ui->stop(ui->user);
}
static inline void portico_window__ui_destroy(const portico_window_ui_host *ui) {
    if (ui && ui->destroy)
        ui->destroy(ui->user);
}

/* Build one frame. Without a UI layer the report is neutral: nothing damaged,
 * nothing animating, opaque black background. */
static inline void portico_window__ui_frame(const portico_window_ui_host *ui,
                                            const portico_window_input *in,
                                            portico_window_ui_frame *out) {
    *out = (portico_window_ui_frame){.clear_color = optics_gfx_color_rgba(0x00, 0x00, 0x00, 0xff)};
    if (ui && ui->frame)
        ui->frame(ui->user, in, out);
}

static inline void portico_window__ui_set_scale(const portico_window_ui_host *ui, float scale) {
    if (ui && ui->set_scale)
        ui->set_scale(ui->user, scale);
}
static inline void portico_window__ui_set_color_scheme(const portico_window_ui_host *ui,
                                                       portico_window_color_scheme scheme) {
    if (ui && ui->set_color_scheme)
        ui->set_color_scheme(ui->user, scheme);
}
static inline void portico_window__ui_set_a11y_prefs(const portico_window_ui_host *ui,
                                                     const portico_window_a11y_prefs *prefs) {
    if (ui && ui->set_a11y_prefs)
        ui->set_a11y_prefs(ui->user, prefs);
}

static inline void portico_window__ui_paste(const portico_window_ui_host *ui, const char *utf8,
                                            size_t len) {
    if (ui && ui->paste)
        ui->paste(ui->user, utf8, len);
}
static inline void portico_window__ui_drop(const portico_window_ui_host *ui, const char *utf8,
                                           size_t len, optics_gfx_point pos) {
    if (ui && ui->drop)
        ui->drop(ui->user, utf8, len, pos);
}
static inline void portico_window__ui_quiesce(const portico_window_ui_host *ui) {
    if (ui && ui->quiesce)
        ui->quiesce(ui->user);
}

static inline uint32_t portico_window__ui_damage_rects(const portico_window_ui_host *ui,
                                                       optics_gfx_rect *rects, uint32_t capacity) {
    return (ui && ui->damage_rects) ? ui->damage_rects(ui->user, rects, capacity) : 0;
}

/* OPTICS_GFX_ERROR_UNSUPPORTED without a UI layer: there is no snapshot to make. */
[[nodiscard]] static inline optics_gfx_result
portico_window__ui_snapshot_create(const portico_window_ui_host *ui,
                                   portico_window_ui_snapshot **out) {
    *out = nullptr;
    return (ui && ui->snapshot_create) ? ui->snapshot_create(ui->user, out)
                                       : OPTICS_GFX_ERROR_UNSUPPORTED;
}
[[nodiscard]] static inline optics_gfx_result
portico_window__ui_snapshot_submit(const portico_window_ui_host *ui,
                                   const portico_window_ui_snapshot *snapshot,
                                   optics_gfx_canvas *canvas) {
    return (ui && ui->snapshot_submit && snapshot) ? ui->snapshot_submit(snapshot, canvas)
                                                   : OPTICS_GFX_ERROR_UNSUPPORTED;
}
[[nodiscard]] static inline optics_gfx_result
portico_window__ui_snapshot_activate(const portico_window_ui_host *ui,
                                     portico_window_ui_snapshot *snapshot) {
    return (ui && ui->snapshot_activate && snapshot) ? ui->snapshot_activate(ui->user, snapshot)
                                                     : OPTICS_GFX_ERROR_UNSUPPORTED;
}
static inline void portico_window__ui_snapshot_retain(const portico_window_ui_host *ui,
                                                      portico_window_ui_snapshot *snapshot) {
    if (ui && ui->snapshot_retain && snapshot)
        (void)ui->snapshot_retain(snapshot);
}
static inline void portico_window__ui_snapshot_release(const portico_window_ui_host *ui,
                                                       portico_window_ui_snapshot *snapshot) {
    if (ui && ui->snapshot_release && snapshot)
        ui->snapshot_release(snapshot);
}

#endif /* PORTICO_WINDOW_UI_HOST_H */
