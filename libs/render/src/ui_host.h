#ifndef PORTICO_RENDER_UI_HOST_H
#define PORTICO_RENDER_UI_HOST_H

#include <portico/render.h>

static inline bool portico_render__ui_start(const portico_render_host *ui,
                                            const portico_render_start_info *info) {
    return !ui || !ui->start || ui->start(ui->window.user, info);
}
static inline void portico_render__ui_stop(const portico_render_host *ui) {
    if (ui && ui->stop)
        ui->stop(ui->window.user);
}
static inline void portico_render__ui_destroy(const portico_render_host *ui) {
    if (ui && ui->destroy)
        ui->destroy(ui->window.user);
}
static inline uint32_t portico_render__ui_damage_rects(const portico_render_host *ui,
                                                       optics_gfx_rect *rects, uint32_t capacity) {
    return (ui && ui->damage_rects) ? ui->damage_rects(ui->window.user, rects, capacity) : 0;
}

/* OPTICS_GFX_ERROR_UNSUPPORTED without a UI layer: there is no snapshot to make. */
[[nodiscard]] static inline optics_gfx_result
portico_render__ui_snapshot_create(const portico_render_host *ui, portico_render_snapshot **out) {
    *out = nullptr;
    return (ui && ui->snapshot_create) ? ui->snapshot_create(ui->window.user, out)
                                       : OPTICS_GFX_ERROR_UNSUPPORTED;
}
[[nodiscard]] static inline optics_gfx_result
portico_render__ui_snapshot_submit(const portico_render_host *ui,
                                   const portico_render_snapshot *snapshot,
                                   optics_gfx_canvas *canvas) {
    return (ui && ui->snapshot_submit && snapshot) ? ui->snapshot_submit(snapshot, canvas)
                                                   : OPTICS_GFX_ERROR_UNSUPPORTED;
}
[[nodiscard]] static inline optics_gfx_result
portico_render__ui_snapshot_activate(const portico_render_host *ui,
                                     portico_render_snapshot *snapshot) {
    return (ui && ui->snapshot_activate && snapshot)
               ? ui->snapshot_activate(ui->window.user, snapshot)
               : OPTICS_GFX_ERROR_UNSUPPORTED;
}
static inline void portico_render__ui_snapshot_retain(const portico_render_host *ui,
                                                      portico_render_snapshot *snapshot) {
    if (ui && ui->snapshot_retain && snapshot)
        (void)ui->snapshot_retain(snapshot);
}
static inline void portico_render__ui_snapshot_release(const portico_render_host *ui,
                                                       portico_render_snapshot *snapshot) {
    if (ui && ui->snapshot_release && snapshot)
        ui->snapshot_release(snapshot);
}

#endif /* PORTICO_RENDER_UI_HOST_H */
