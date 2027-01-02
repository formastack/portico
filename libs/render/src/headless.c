#include <optics/gfx/canvas.h>
#include <optics/gfx/canvas_cpu.h>
#include <optics/gfx/core.h>
#include <portico/render/headless.h>

#include "frame/frame_mailbox.h"
#include "record.h"
#include "ui_host.h"
#include <stdlib.h>
#include <string.h>

struct portico_render_headless {
    portico_window_headless *window;
    optics_gfx_result result;
    bool ui_started;
    float scale;
    uint32_t px_width;
    uint32_t px_height;
    portico_render_headless_desc opts;
    optics_gfx_device *device;
    optics_gfx_surface *surface;
    optics_gfx_canvas *canvas;
};

static optics_gfx_result hl_create_targets(portico_render_headless *s) {
    /* Native window backends replay into a pixel-space canvas. Both the
     * UI snapshot and the host recorder already encode the display scale. */
    if (s->opts.gpu) {
        optics_gfx_surface_desc sd = OPTICS_GFX_SURFACE_DESC_INIT;
        sd.width = s->px_width;
        sd.height = s->px_height;
        optics_gfx_result res = optics_gfx_surface_create(s->device, &sd, &s->surface);
        if (res != OPTICS_GFX_OK)
            return res;

        optics_gfx_canvas_desc cd = {
            .type = OPTICS_GFX_TYPE_CANVAS_DESC,
            .surface = s->surface,
        };
        res = optics_gfx_canvas_create(&cd, &s->canvas);
        if (res != OPTICS_GFX_OK) {
            optics_gfx_surface_release(s->surface);
            s->surface = nullptr;
            return res;
        }
    } else {
        optics_gfx_canvas_desc cd = {
            .type = OPTICS_GFX_TYPE_CANVAS_DESC,
            .backend = OPTICS_GFX_CANVAS_BACKEND_CPU,
            .width = s->px_width,
            .height = s->px_height,
        };
        optics_gfx_result res = optics_gfx_canvas_create(&cd, &s->canvas);
        if (res != OPTICS_GFX_OK)
            return res;
    }

    return OPTICS_GFX_OK;
}

static void hl_release_targets(portico_render_headless *s) {
    if (s->canvas) {
        optics_gfx_canvas_release(s->canvas);
        s->canvas = nullptr;
    }
    if (s->surface) {
        optics_gfx_surface_release(s->surface);
        s->surface = nullptr;
    }
}

static bool start(void *user, const portico_window_headless_frame *frame,
                  const portico_window_ui_services *services) {
    portico_render_headless *s = user;
    s->px_width = frame->width;
    s->px_height = frame->height;
    s->scale = frame->scale;
    s->result = hl_create_targets(s);
    if (s->result != OPTICS_GFX_OK)
        return false;
    const portico_render_start_info info = {
        .device = s->device, .scale = s->scale, .dark = s->opts.dark, .services = *services};
    s->ui_started = portico_render__ui_start(s->opts.ui, &info);
    if (!s->ui_started) {
        s->result = OPTICS_GFX_ERROR_BACKEND_FAILURE;
        return false;
    }
    if (s->opts.start && !s->opts.start(s->device, s->opts.user)) {
        /* UI startup succeeded. Let the window unwind that layer through
         * its normal stop hook after the final drain. The public create
         * call reports the failure and never hands out this session. */
        s->opts.stop = nullptr;
        s->result = OPTICS_GFX_ERROR_BACKEND_FAILURE;
    }
    return true;
}

static void stop(void *user) {
    portico_render_headless *s = user;
    if (s->opts.stop)
        s->opts.stop(s->device, s->opts.user);
    portico_render__ui_stop(s->opts.ui);
}

static portico_window_event_disposition event(portico_window_event *ev, void *user) {
    portico_render_headless *s = user;
    return s->opts.on_event(ev, s->opts.user);
}

static optics_gfx_result draw(portico_render_headless *s,
                              const portico_window_headless_frame *output) {
    if (!s->canvas || s->px_width != output->width || s->px_height != output->height ||
        s->scale != output->scale) {
        if (s->device) {
            const optics_gfx_result idle = optics_gfx_device_wait_idle(s->device);
            if (idle != OPTICS_GFX_OK)
                return idle;
        }
        hl_release_targets(s);
        s->px_width = output->width;
        s->px_height = output->height;
        s->scale = output->scale;
        optics_gfx_result target = hl_create_targets(s);
        if (target != OPTICS_GFX_OK)
            return target;
    }
    optics_gfx_display_list *host_list = nullptr;
    optics_gfx_result res =
        portico_render_record(s->opts.record, s->scale, s->opts.user, &host_list);
    if (res != OPTICS_GFX_OK)
        return res;
    portico_render_snapshot *snap = nullptr;
    if (s->opts.ui && s->opts.ui->snapshot_create) {
        res = portico_render__ui_snapshot_create(s->opts.ui, &snap);
        if (res != OPTICS_GFX_OK) {
            optics_gfx_display_list_release(host_list);
            return res;
        }
    }

    const bool force_full = output->full_damage || host_list || s->opts.prepare;
    const portico_render_frame_damage dmg = portico_render_frame_ui_damage(
        s->opts.ui, s->scale, (int32_t)s->px_width, (int32_t)s->px_height, force_full);
    optics_gfx_canvas_pass_desc pass = {
        .type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
        .clear_color = s->opts.no_clear ? nullptr : &output->clear_color,
        .clear_extent = dmg.full,
        .damage = {.rects = dmg.rects, .count = dmg.count},
    };
    portico_render_pass_scope scope;
    if (s->opts.gpu) {
        res = portico_render_frame_begin(s->surface, &dmg, &pass.frame);
        if (res == OPTICS_GFX_OK) {
            if (s->opts.prepare)
                s->opts.prepare(pass.frame, s->canvas, s->device, s->scale, s->opts.user);
            scope = portico_render_frame_pass_scope(pass.frame);
            pass.clear_extent = scope.full;
            pass.damage = (optics_gfx_damage){.rects = scope.rects, .count = scope.count};
        }
    }
    if (res == OPTICS_GFX_OK) {
        res = portico_render_replay(s->canvas, &pass, host_list, s->opts.ui,
                                    s->opts.ui && s->opts.ui->snapshot_submit ? snap : nullptr);
        if (pass.frame) {
            const optics_gfx_result submitted = optics_gfx_frame_submit(pass.frame);
            if (submitted != OPTICS_GFX_OK)
                res = submitted;
            else if (res == OPTICS_GFX_OK)
                res = optics_gfx_frame_present(pass.frame);
            else
                optics_gfx_frame_abandon(pass.frame);
        }
    }
    if (res == OPTICS_GFX_OK && snap && s->opts.ui->snapshot_activate)
        res = portico_render__ui_snapshot_activate(s->opts.ui, snap);
    portico_render__ui_snapshot_release(s->opts.ui, snap);
    optics_gfx_display_list_release(host_list);
    return res;
}

static bool frame(void *user, const portico_window_headless_frame *output) {
    portico_render_headless *s = user;
    s->result = draw(s, output);
    return s->result == OPTICS_GFX_OK;
}

PORTICO_RENDER_API optics_gfx_result portico_render_headless_create(
    const portico_render_headless_desc *desc, portico_render_headless **out) {
    if (!out)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;
    *out = nullptr;
    if (!desc)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;

    portico_render_headless *s = calloc(1u, sizeof *s);
    if (!s)
        return OPTICS_GFX_ERROR_OUT_OF_MEMORY;

    s->opts = *desc;
    optics_gfx_result res = OPTICS_GFX_OK;
    if (s->opts.gpu) {
        optics_gfx_device_desc dd = OPTICS_GFX_DEVICE_DESC_INIT;
        dd.headless = true;
        dd.frames_in_flight = 2u;
        res = optics_gfx_device_create(&dd, &s->device);
        if (res != OPTICS_GFX_OK) {
            free(s);
            return res;
        }
    }

    const portico_window_headless_desc options = {.width = desc->width,
                                                  .height = desc->height,
                                                  .scale = desc->scale,
                                                  .ui = s->opts.ui ? &s->opts.ui->window : nullptr,
                                                  .on_event = s->opts.on_event ? event : nullptr,
                                                  .user = s,
                                                  .start = start,
                                                  .stop = stop,
                                                  .frame = frame,
                                                  .allow_skip = s->opts.record != nullptr ||
                                                                s->opts.prepare != nullptr};
    s->result = OPTICS_GFX_ERROR_OUT_OF_MEMORY;
    if (!portico_window_headless_create(&options, &s->window) || s->result != OPTICS_GFX_OK) {
        res = s->result;
        portico_render_headless_destroy(s);
        *out = nullptr;
        return res;
    }
    *out = s;
    return OPTICS_GFX_OK;
}
void portico_render_headless_destroy(portico_render_headless *s) {
    if (!s)
        return;
    portico_window_headless_destroy(s->window);
    s->window = nullptr;
    if (s->device)
        (void)optics_gfx_device_wait_idle(s->device);
    if (s->ui_started)
        portico_render__ui_destroy(s->opts.ui);
    hl_release_targets(s);
    if (s->device)
        optics_gfx_device_release(s->device);
    free(s);
}
bool portico_render_headless_push_event(portico_render_headless *s,
                                        const portico_window_event *ev) {
    return s && portico_window_headless_push_event(s->window, ev);
}
optics_gfx_result portico_render_headless_step(portico_render_headless *s, float dt_seconds) {
    if (!s)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;
    return portico_window_headless_step(s->window, dt_seconds) ? OPTICS_GFX_OK : s->result;
}

PORTICO_RENDER_API bool portico_render_headless_pixel_size(const portico_render_headless *s,
                                                           uint32_t *out_width,
                                                           uint32_t *out_height) {
    if (!s || !s->canvas)
        return false;
    if (out_width)
        *out_width = s->px_width;
    if (out_height)
        *out_height = s->px_height;
    return true;
}

PORTICO_RENDER_API optics_gfx_result portico_render_headless_read_pixels(
    const portico_render_headless *s, uint8_t *out_rgba, size_t byte_cap) {
    if (!s || !out_rgba)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;
    if (!s->canvas || !s->window || !portico_window_headless_frame_count(s->window) ||
        s->result != OPTICS_GFX_OK)
        return OPTICS_GFX_ERROR_INVALID_STATE;
    if (s->px_height && s->px_width > byte_cap / 4u / s->px_height)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;

    if (s->opts.gpu) {
        const size_t need = (size_t)s->px_width * s->px_height * 4u;
        return optics_gfx_surface_read_pixels(s->surface, out_rgba, need);
    }

    uint32_t w = 0u, h = 0u, stride = 0u;
    const uint8_t *px = optics_gfx_canvas_read_pixels(s->canvas, &w, &h, &stride);
    if (!px || w != s->px_width || h != s->px_height)
        return OPTICS_GFX_ERROR_INVALID_STATE;
    for (uint32_t y = 0u; y < h; ++y)
        memcpy(out_rgba + (size_t)y * w * 4u, px + (size_t)y * stride, (size_t)w * 4u);
    return OPTICS_GFX_OK;
}

bool portico_render_headless_is_closed(const portico_render_headless *s) {
    return !s || portico_window_headless_is_closed(s->window);
}
uint64_t portico_render_headless_frame_count(const portico_render_headless *s) {
    return s ? portico_window_headless_frame_count(s->window) : 0;
}
bool portico_render_headless_last_presented(const portico_render_headless *s) {
    return s && portico_window_headless_last_presented(s->window);
}
void portico_render_headless_a11y_walk(const portico_render_headless *s,
                                       portico_window_a11y_visit_fn visit, void *user) {
    if (s)
        portico_window_headless_a11y_walk(s->window, visit, user);
}
void portico_render_headless_a11y_activate(portico_render_headless *s, portico_window_node_id id) {
    if (s)
        portico_window_headless_a11y_activate(s->window, id);
}
void portico_render_headless_a11y_focus(portico_render_headless *s, portico_window_node_id id) {
    if (s)
        portico_window_headless_a11y_focus(s->window, id);
}
