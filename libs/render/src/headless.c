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
    bool dark;
    bool gpu;
    bool no_clear;
    bool need_full_damage;
    const portico_render_host *ui;
    portico_window_event_fn on_event;
    portico_render_start_fn start_fn;
    portico_render_stop_fn stop_fn;
    portico_render_record_fn record_fn;
    portico_render_prepare_fn prepare_fn;
    void *user;

    optics_gfx_device *device;
    optics_gfx_surface *surface;
    optics_gfx_canvas *canvas;
};
static optics_gfx_result hl_create_targets(portico_render_headless *s) {

    /* Native window backends replay into a pixel-space canvas. Both the
     * UI snapshot and the host recorder already encode the display scale. */
    if (s->gpu) {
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

    s->need_full_damage = true;
    return OPTICS_GFX_OK;
}

static void hl_release_targets(portico_render_headless *s) {
    if (s->device)
        (void)optics_gfx_device_wait_idle(s->device);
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
        .device = s->device, .scale = s->scale, .dark = s->dark, .services = *services};
    s->ui_started = portico_render__ui_start(s->ui, &info);
    if (!s->ui_started) {
        s->result = OPTICS_GFX_ERROR_BACKEND_FAILURE;
        return false;
    }
    if (s->start_fn && !s->start_fn(s->device, s->user)) {
        /* UI startup succeeded. Let the window unwind that layer through
         * its normal stop hook after the final drain. The public create
         * call reports the failure and never hands out this session. */
        s->stop_fn = nullptr;
        s->result = OPTICS_GFX_ERROR_BACKEND_FAILURE;
    }
    return true;
}
static void stop(void *user) {
    portico_render_headless *s = user;
    if (s->stop_fn)
        s->stop_fn(s->device, s->user);
    portico_render__ui_stop(s->ui);
}
static portico_window_event_disposition event(portico_window_event *ev, void *user) {
    portico_render_headless *s = user;
    return s->on_event(ev, s->user);
}
static optics_gfx_result draw(portico_render_headless *s,
                              const portico_window_headless_frame *output) {
    if (!s->canvas || s->px_width != output->width || s->px_height != output->height ||
        s->scale != output->scale) {
        hl_release_targets(s);
        s->px_width = output->width;
        s->px_height = output->height;
        s->scale = output->scale;
        optics_gfx_result target = hl_create_targets(s);
        if (target != OPTICS_GFX_OK)
            return target;
    }
    s->need_full_damage = output->full_damage;
    optics_gfx_display_list *host_list = nullptr;
    if (s->record_fn) {
        portico_render_opts tmp = {
            .record = s->record_fn,
            .user = s->user,
        };
        host_list = portico_render_record(&tmp, s->scale);
        if (!host_list)
            return OPTICS_GFX_ERROR_BACKEND_FAILURE;
    }

    portico_render_snapshot *snap = nullptr;
    optics_gfx_result res = OPTICS_GFX_OK;
    if (s->ui && s->ui->snapshot_create) {
        res = s->ui->snapshot_create(s->ui->window.user, &snap);
        if (res != OPTICS_GFX_OK) {
            if (host_list)
                optics_gfx_display_list_release(host_list);

            return res;
        }
    }

    const optics_gfx_color clear_color = output->clear_color;
    const optics_gfx_color *clear_ptr = s->no_clear ? nullptr : &clear_color;
    const bool force_full = s->need_full_damage || host_list != nullptr || s->prepare_fn != nullptr;
    portico_render_frame_damage dmg = portico_render_frame_ui_damage(
        s->ui, s->scale, (int32_t)s->px_width, (int32_t)s->px_height, force_full);

    if (s->gpu) {
        optics_gfx_frame *frame = nullptr;
        res = portico_render_frame_begin(s->surface, &dmg, &frame);
        if (res == OPTICS_GFX_OK) {
            if (s->prepare_fn)
                s->prepare_fn(frame, s->canvas, s->device, s->scale, s->user);
            portico_render_pass_scope scope = portico_render_frame_pass_scope(frame);
            optics_gfx_canvas_pass_desc pd = {
                .type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
                .frame = frame,
                .clear_color = clear_ptr,
                .damage = scope.full
                              ? (optics_gfx_damage){}
                              : (optics_gfx_damage){.rects = scope.rects, .count = scope.count},
            };
            res = optics_gfx_canvas_begin(s->canvas, &pd);
            if (res == OPTICS_GFX_OK) {
                if (host_list)
                    res = optics_gfx_canvas_submit_display_list(
                        s->canvas,
                        &(optics_gfx_canvas_submit_display_list_opts){.list = host_list});
                if (res == OPTICS_GFX_OK && snap && s->ui && s->ui->snapshot_submit)
                    res = s->ui->snapshot_submit(snap, s->canvas);
                optics_gfx_result end_res = optics_gfx_canvas_end(s->canvas);
                if (res == OPTICS_GFX_OK)
                    res = end_res;
            }
            optics_gfx_result submit_res = optics_gfx_frame_submit(frame);
            if (res == OPTICS_GFX_OK) {
                if (submit_res == OPTICS_GFX_OK)
                    res = optics_gfx_frame_present(frame);
                else
                    res = submit_res;
            } else if (submit_res == OPTICS_GFX_OK) {
                optics_gfx_frame_abandon(frame);
            }
        }
    } else {
        optics_gfx_canvas_pass_desc pd = {
            .type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
            .clear_color = clear_ptr,
            .damage = dmg.full ? (optics_gfx_damage){}
                               : (optics_gfx_damage){.rects = dmg.rects, .count = dmg.count},
        };
        res = optics_gfx_canvas_begin(s->canvas, &pd);
        if (res == OPTICS_GFX_OK) {
            if (host_list)
                res = optics_gfx_canvas_submit_display_list(
                    s->canvas, &(optics_gfx_canvas_submit_display_list_opts){.list = host_list});
            if (res == OPTICS_GFX_OK && snap && s->ui && s->ui->snapshot_submit)
                res = s->ui->snapshot_submit(snap, s->canvas);
            optics_gfx_result end_res = optics_gfx_canvas_end(s->canvas);
            if (res == OPTICS_GFX_OK)
                res = end_res;
        }
    }

    if (res == OPTICS_GFX_OK && snap && s->ui && s->ui->snapshot_activate)
        res = s->ui->snapshot_activate(s->ui->window.user, snap);

    if (snap && s->ui && s->ui->snapshot_release)
        s->ui->snapshot_release(snap);
    if (host_list)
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

    s->dark = desc->dark;
    s->gpu = desc->gpu;
    s->no_clear = desc->no_clear;
    s->ui = desc->ui;
    s->on_event = desc->on_event;
    s->start_fn = desc->start;
    s->stop_fn = desc->stop;
    s->record_fn = desc->record;
    s->prepare_fn = desc->prepare;
    s->user = desc->user;
    optics_gfx_result res = OPTICS_GFX_OK;
    if (s->gpu) {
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
                                                  .ui = s->ui ? &s->ui->window : nullptr,
                                                  .on_event = s->on_event ? event : nullptr,
                                                  .user = s,
                                                  .start = start,
                                                  .stop = stop,
                                                  .frame = frame,
                                                  .allow_skip = s->record_fn != nullptr};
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
    if (s->device)
        (void)optics_gfx_device_wait_idle(s->device);
    if (s->ui_started)
        portico_render__ui_destroy(s->ui);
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
    if (!s)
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
    const size_t need = (size_t)s->px_width * (size_t)s->px_height * 4u;
    if (byte_cap < need)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;

    if (s->gpu) {
        if (!s->surface)
            return OPTICS_GFX_ERROR_INVALID_STATE;
        return optics_gfx_surface_read_pixels(s->surface, out_rgba, need);
    }

    if (!s->canvas)
        return OPTICS_GFX_ERROR_INVALID_STATE;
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
