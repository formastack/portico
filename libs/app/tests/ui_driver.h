#include <portico/render.h>
/*
 * ui_driver.h — Playwright-style semantic automation driver over public
 * portico_app_headless + portico_render_headless APIs.
 *
 * Uses strictly public headers (<portico/app.h>), so unit, integration, and
 * public-API E2E tests can drive real portico_app applications by semantic
 * role/name instead of hardcoded coordinates.
 */
#ifndef PORTICO_UI_DRIVER_H
#define PORTICO_UI_DRIVER_H

#include <portico/app.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct portico_driver_node {
    portico_window_node_id id;
    portico_window_node_id parent;
    portico_window_role role;
    uint32_t flags;
    optics_gfx_rect bounds;
    char name[128];
    char value[256];
} portico_driver_node;

typedef struct portico_driver {
    portico_app_headless *app;
    portico_render_headless *win;
    float scale;
} portico_driver;

/* Open a headless portico_app session and render its initial layout frame. */
[[nodiscard]] optics_gfx_result portico_driver_open(portico_driver *d,
                                                    const portico_app_headless_opts *opts);

/* Stop and release the headless app session. */
void portico_driver_close(portico_driver *d);

/* Advance one frame (dt <= 0 uses 1/60 s). */
[[nodiscard]] optics_gfx_result portico_driver_step(portico_driver *d, float dt_seconds);

/* Locate a widget in the active semantic tree by role and optional exact name.
 * Passing role == PORTICO_WINDOW_ROLE_NONE matches any role; name == nullptr
 * matches the first node of that role. */
[[nodiscard]] bool portico_driver_find(const portico_driver *d, portico_window_role role,
                                       const char *name, portico_driver_node *out);

/* Count all semantic nodes currently exposed by the activated snapshot. */
[[nodiscard]] uint32_t portico_driver_a11y_count(const portico_driver *d);

/* Click at logical coordinates (press frame + release frame). */
[[nodiscard]] optics_gfx_result portico_driver_click_at(portico_driver *d, float x, float y);

/* Locate a widget by semantic role + name and click its centre. */
[[nodiscard]] optics_gfx_result portico_driver_click(portico_driver *d, portico_window_role role,
                                                     const char *name);

/* Locate a text widget by role + name, focus it with a click, and commit UTF-8 text. */
[[nodiscard]] optics_gfx_result portico_driver_type_into(portico_driver *d,
                                                         portico_window_role role, const char *name,
                                                         const char *utf8);

/* Inject a key press + release edge with modifiers across two frames. */
[[nodiscard]] optics_gfx_result portico_driver_press_key(portico_driver *d, int key, uint32_t mods);

/* Activate a semantic node through the accessibility action verb and step one frame. */
[[nodiscard]] optics_gfx_result portico_driver_activate(portico_driver *d, portico_window_role role,
                                                        const char *name);

/* Resize the logical viewport and step one frame. */
[[nodiscard]] optics_gfx_result portico_driver_resize(portico_driver *d, uint32_t width,
                                                      uint32_t height);

/* Change device-pixel scale and step one frame. */
[[nodiscard]] optics_gfx_result portico_driver_set_scale(portico_driver *d, float scale);

/* Allocate and capture a fresh RGBA8 snapshot of the presented pixels. Caller frees *out_rgba. */
[[nodiscard]] optics_gfx_result portico_driver_capture_alloc(const portico_driver *d,
                                                             uint8_t **out_rgba, uint32_t *out_w,
                                                             uint32_t *out_h);

/* Count pixels inside logical `rect` whose RGB channel L1 diff exceeds `threshold`. */
[[nodiscard]] size_t portico_driver_diff_rect(const portico_driver *d, const uint8_t *a,
                                              const uint8_t *b, optics_gfx_rect logical_rect,
                                              int threshold);

#endif /* PORTICO_UI_DRIVER_H */
