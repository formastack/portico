/* ui_host.h — null-safe calls into the UI host (window/host.h).
 *
 * Every backend reaches the UI layer through these and nothing else, so a
 * missing host (`portico_window_opts.ui == nullptr`) or a missing entry behaves the
 * same on Wayland, Win32 and Cocoa: a no-op with a neutral result. */
#ifndef PORTICO_WINDOW_UI_HOST_H
#define PORTICO_WINDOW_UI_HOST_H

#include <portico/window/host.h>

/* Build one frame. Without a UI layer the report is neutral: nothing damaged,
 * nothing animating, opaque black background. */
static inline void portico_window__ui_frame(const portico_window_ui_host *ui,
                                            const portico_window_input *in,
                                            portico_window_ui_frame *out) {
    *out = (portico_window_ui_frame){.clear_color = UINT32_C(0xff000000)};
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
                                           size_t len, portico_window_point pos) {
    if (ui && ui->drop)
        ui->drop(ui->user, utf8, len, pos);
}
static inline void portico_window__ui_quiesce(const portico_window_ui_host *ui) {
    if (ui && ui->quiesce)
        ui->quiesce(ui->user);
}

#endif
