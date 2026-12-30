/* The Optics adapter owns the device across native window replacements.
 * Only the producer accesses the host. The consumer sees retained packets. */
#include "frame/backing.h"
#include "frame/frame_capture.h"
#include "frame/frame_mailbox.h"
#include "record.h"
#include "ui_host.h"
#include <portico/window/presentation.h>
#include <stdio.h>
#include <string.h>
#ifdef __ANDROID__
#include <android/log.h>
static void log_message(optics_gfx_log_level level, const char *file, int line, const char *fmt,
                        const char *msg, void *user) {
    const int priority = level == OPTICS_GFX_LOG_ERROR  ? ANDROID_LOG_ERROR
                         : level == OPTICS_GFX_LOG_WARN ? ANDROID_LOG_WARN
                         : level == OPTICS_GFX_LOG_INFO ? ANDROID_LOG_INFO
                                                        : ANDROID_LOG_DEBUG;
    __android_log_print(priority, "Optics", "%s:%d %s", file ? file : "gfx", line, msg ? msg : "");
}
#else
static const optics_gfx_log_fn log_message = optics_gfx_console_logger;
#endif

typedef struct renderer {
    const portico_render_opts *opts;
    optics_gfx_device *device;
    optics_gfx_surface *surface;
    optics_gfx_canvas *canvas;
    portico_render_frame_mailbox mailbox;
    portico_render_frame_packet *claimed;
    portico_render_present_state state;
    portico_render_backing backing;
    bool ui_started, started, mailbox_active, threaded;
} renderer;

static portico_window_result translate(optics_gfx_result r) {
    switch (r) {
    case OPTICS_GFX_OK:
        return PORTICO_WINDOW_OK;
    case OPTICS_GFX_ERROR_TIMEOUT:
        return PORTICO_WINDOW_RETRY;
    case OPTICS_GFX_ERROR_SURFACE_LOST:
        return PORTICO_WINDOW_OUTDATED;
    case OPTICS_GFX_ERROR_NATIVE_SURFACE_LOST:
        return PORTICO_WINDOW_SURFACE_LOST;
    case OPTICS_GFX_ERROR_DEVICE_LOST:
        return PORTICO_WINDOW_DEVICE_LOST;
    default:
        return PORTICO_WINDOW_FAILED;
    }
}

static portico_window_result setup_failure(const char *stage, optics_gfx_result r) {
    const portico_window_result result = translate(r);
    optics_gfx_error_info info = {};
    optics_gfx_get_last_error(&info);
    const char *detail = info.code == r && info.function && strcmp(info.function, stage) == 0
                             ? info.message
                             : nullptr;
    char message[512];
    snprintf(message, sizeof message, "%s failed (%s)%s%s", stage, optics_gfx_result_string(r),
             detail ? ": " : "", detail ? detail : "");
    log_message(result == PORTICO_WINDOW_FAILED || result == PORTICO_WINDOW_DEVICE_LOST
                    ? OPTICS_GFX_LOG_ERROR
                    : OPTICS_GFX_LOG_WARN,
                "portico-render", 0, "%s", message, nullptr);
    return result;
}

static portico_window_buffer_info buffer_info(void *user) {
    renderer *p = user;
    optics_gfx_surface_info info = {};
    optics_gfx_surface_get_info(p->surface, &info);
    return (portico_window_buffer_info){info.width, info.height, (uint32_t)info.rotation};
}
static portico_window_result detach(void *user) {
    renderer *p = user;
    if (p->mailbox_active)
        portico_render_mailbox_destroy(&p->mailbox);
    p->mailbox_active = false;
    p->claimed = nullptr;
    const optics_gfx_result idle =
        p->device ? optics_gfx_device_wait_idle(p->device) : OPTICS_GFX_OK;
    if (p->canvas)
        optics_gfx_canvas_release(p->canvas);
    if (p->surface)
        optics_gfx_surface_release(p->surface);
    p->canvas = nullptr;
    p->surface = nullptr;
    p->state = (portico_render_present_state){};
    return translate(idle);
}

static void shutdown_renderer(void *user) {
    renderer *p = user;
    const portico_render_opts *cfg = p->opts;
    if (p->started && cfg->stop)
        cfg->stop(p->device, cfg->user);
    if (p->ui_started)
        portico_render__ui_stop(cfg->ui);
    detach(p);
    if (p->ui_started)
        portico_render__ui_destroy(cfg->ui);
    if (p->device)
        optics_gfx_device_release(p->device);
    p->started = p->ui_started = false;
    p->device = nullptr;
}

static portico_window_result configure(void *user, const portico_window_surface *window,
                                       const portico_window_ui_services *services, bool dark) {
    renderer *p = user;
    const portico_render_opts *cfg = p->opts;
    optics_gfx_surface_native_desc native = OPTICS_GFX_SURFACE_NATIVE_DESC_INIT;
    native.handle_a = window->window;
    switch (window->kind) {
    case PORTICO_WINDOW_SURFACE_WAYLAND:
    case PORTICO_WINDOW_SURFACE_WIN32:
        native.kind = window->kind == PORTICO_WINDOW_SURFACE_WAYLAND
                          ? OPTICS_GFX_NATIVE_SURFACE_WAYLAND
                          : OPTICS_GFX_NATIVE_SURFACE_WIN32;
        native.handle_a = window->display;
        native.handle_b = window->window;
        break;
    case PORTICO_WINDOW_SURFACE_COCOA:
        native.kind = OPTICS_GFX_NATIVE_SURFACE_COCOA;
        break;
    case PORTICO_WINDOW_SURFACE_ANDROID:
        native.kind = OPTICS_GFX_NATIVE_SURFACE_ANDROID;
        break;
    default:
        return PORTICO_WINDOW_FAILED;
    }
    if (!p->device) {
        optics_gfx_device_desc d = OPTICS_GFX_DEVICE_DESC_INIT;
        d.presentation = native.kind;
        d.frames_in_flight = 2;
        d.validation = OPTICS_GFX_VALIDATION_AUTO;
        d.log = log_message;
        optics_gfx_result r = optics_gfx_device_create(&d, &p->device);
        if (r != OPTICS_GFX_OK)
            return setup_failure("optics_gfx_device_create", r);
    }
    if (!p->surface) {
        optics_gfx_surface_desc sd = OPTICS_GFX_SURFACE_DESC_INIT;
        sd.next = &native;
        sd.width = window->width;
        sd.height = window->height;
        sd.vsync = window->kind == PORTICO_WINDOW_SURFACE_ANDROID;
        optics_gfx_result r = optics_gfx_surface_create(p->device, &sd, &p->surface);
        if (r != OPTICS_GFX_OK)
            return setup_failure("optics_gfx_surface_create", r);
        optics_gfx_canvas_desc cd = OPTICS_GFX_CANVAS_DESC_INIT;
        cd.surface = p->surface;
        r = optics_gfx_canvas_create(&cd, &p->canvas);
        if (r != OPTICS_GFX_OK) {
            const portico_window_result result = setup_failure("optics_gfx_canvas_create", r);
            detach(p);
            return result;
        }
    } else {
        optics_gfx_result r = optics_gfx_surface_resize(p->surface, window->width, window->height);
        if (r != OPTICS_GFX_OK)
            return setup_failure("optics_gfx_surface_resize", r);
    }
    if (!p->started) {
        const portico_render_start_info info = {
            .device = p->device, .scale = window->scale, .dark = dark, .services = *services};
        p->ui_started = portico_render__ui_start(cfg->ui, &info);
        if (!p->ui_started || (cfg->start && !cfg->start(p->device, cfg->user)))
            return PORTICO_WINDOW_FAILED;
        p->started = true;
    }
    if (p->mailbox_active)
        portico_render_mailbox_destroy(&p->mailbox);
    portico_render_mailbox_init(&p->mailbox, cfg->ui);
    p->mailbox_active = true;
    p->backing = (portico_render_backing){};
    p->state = (portico_render_present_state){};
    return PORTICO_WINDOW_OK;
}

static bool publish(void *user, const portico_window_ticket *ticket) {
    renderer *p = user;
    const portico_render_opts *cfg = p->opts;
    const portico_render_host *ui = cfg->ui;
    /* A prepare callback can produce resources for the recorder. Such hosts
     * always run inline and record only after preparation succeeds. */
    const bool record_now = cfg->record && !cfg->prepare;
    const int64_t start = record_now ? portico_window_now_ns() : 0;
    optics_gfx_display_list *host =
        record_now ? portico_render_record(cfg, ticket->surface.scale) : nullptr;
    if (record_now && !host)
        return false;
    int64_t elapsed = record_now ? portico_window_now_ns() - start : 0;
    portico_render_snapshot *snap = nullptr;
    if (ui && ui->snapshot_create &&
        portico_render__ui_snapshot_create(ui, &snap) != OPTICS_GFX_OK) {
        if (host)
            optics_gfx_display_list_release(host);
        return false;
    }
    const portico_render_frame_packet_desc desc = {
        .snapshot = snap,
        .host_list = host,
        .width = ticket->width,
        .height = ticket->height,
        .scale = ticket->surface.scale,
        .clear_color = ticket->clear_color,
        .has_clear = !cfg->no_clear,
        .surface_forced = ticket->forced,
        .has_host_content = cfg->record || cfg->prepare,
    };
    portico_render_frame_packet *pkt = portico_render_mailbox_prepare(&p->mailbox, &desc);
    pkt->ticket = *ticket;
    pkt->host_record_ns = elapsed;
    portico_render_mailbox_publish(&p->mailbox, pkt);
    bool ok =
        !p->threaded || !snap || portico_render__ui_snapshot_activate(ui, snap) == OPTICS_GFX_OK;
    if (ui && ui->snapshot_retain)
        portico_render__ui_snapshot_release(ui, snap);
    if (host)
        optics_gfx_display_list_release(host);
    return ok;
}

static const portico_window_ticket *claim(void *user) {
    renderer *p = user;
    p->claimed = portico_render_mailbox_claim(&p->mailbox);
    return p->claimed ? &p->claimed->ticket : nullptr;
}

static portico_window_result draw(void *user, const portico_window_commit *commit,
                                  portico_window_timing *timing) {
    renderer *p = user;
    portico_render_frame_packet *pkt = p->claimed;
    const portico_window_surface *window = &pkt->ticket.surface;
    const bool android = window->kind == PORTICO_WINDOW_SURFACE_ANDROID;
    optics_gfx_surface_info info = {};
    optics_gfx_surface_get_info(p->surface, &info);
    const portico_render_extent target =
        portico_render_backing_target(&pkt->ticket, &info, &p->backing);
    if (timing)
        timing->resize_ns = 0;
    if (!android && (info.width != target.width || info.height != target.height)) {
        const int64_t start = timing ? portico_window_now_ns() : 0;
        const optics_gfx_result resize =
            portico_render_backing_resize(p->surface, target, window, &info);
        if (timing)
            timing->resize_ns = portico_window_now_ns() - start;
        if (resize != OPTICS_GFX_OK)
            return translate(resize);
        p->state = (portico_render_present_state){};
    }
    portico_render_backing_record(&p->backing, &pkt->ticket);
    optics_gfx_frame *frame = nullptr;
    portico_render_frame_damage damage =
        portico_render_present_buffer_damage(&p->state, pkt, &info);
    /* Android must be able to join its worker during native surface teardown. */
    optics_gfx_result r = portico_render_frame_acquire(
        p->surface, &damage, android ? UINT64_C(32000000) : OPTICS_GFX_DEFAULT_FRAME_TIMEOUT_NS,
        &frame);
    if (!android && r == OPTICS_GFX_ERROR_SURFACE_LOST) {
        p->backing = (portico_render_backing){};
        const int64_t start = timing ? portico_window_now_ns() : 0;
        r = optics_gfx_surface_resize(p->surface, window->width, window->height);
        if (timing)
            timing->resize_ns += portico_window_now_ns() - start;
        optics_gfx_surface_get_info(p->surface, &info);
        p->state = (portico_render_present_state){};
        damage.full = true;
        if (r == OPTICS_GFX_OK)
            r = portico_render_frame_begin(p->surface, &damage, &frame);
    }
    if (timing) {
        timing->host_record_ns = pkt->host_record_ns;
        timing->acquired = timing->recorded = timing->submitted = portico_window_now_ns();
    }
    if (r != OPTICS_GFX_OK)
        return translate(r);
    if (p->opts->prepare) {
        p->opts->prepare(frame, p->canvas, p->device, pkt->scale, p->opts->user);
        if (p->opts->record) {
            const int64_t start = timing ? portico_window_now_ns() : 0;
            pkt->host_list = portico_render_record(p->opts, pkt->scale);
            if (timing)
                timing->host_record_ns = portico_window_now_ns() - start;
            if (!pkt->host_list)
                r = OPTICS_GFX_ERROR_BACKEND_FAILURE;
        }
    }

    const portico_render_pass_scope scope = portico_render_frame_pass_scope(frame);
    const optics_gfx_canvas_pass_desc pass = {
        .type = OPTICS_GFX_TYPE_CANVAS_PASS_DESC,
        .frame = frame,
        .clear_extent = scope.full,
        .clear_color = pkt->has_clear ? &pkt->clear_color : nullptr,
        .damage = scope.full ? (optics_gfx_damage){}
                             : (optics_gfx_damage){.rects = scope.rects, .count = scope.count},
    };
    if (r == OPTICS_GFX_OK)
        r = optics_gfx_canvas_begin(p->canvas, &pass);
    if (r == OPTICS_GFX_OK) {
        if (pkt->host_list)
            r = optics_gfx_canvas_submit_display_list(
                p->canvas, &(optics_gfx_canvas_submit_display_list_opts){.list = pkt->host_list});
        if (r == OPTICS_GFX_OK && pkt->snapshot)
            r = portico_render__ui_snapshot_submit(p->opts->ui, pkt->snapshot, p->canvas);
        const optics_gfx_result end = optics_gfx_canvas_end(p->canvas);
        if (r == OPTICS_GFX_OK)
            r = end;
    }
    if (timing)
        timing->recorded = portico_window_now_ns();
    portico_render__capture_job capture = {};
    if (r == OPTICS_GFX_OK) {
        const bool fits = pkt->ticket.crop_to_surface && info.width >= window->width &&
                          info.height >= window->height;
        const optics_gfx_readback_region visible = {
            .width = fits ? window->width : info.width,
            .height = fits ? window->height : info.height,
        };
        portico_render__capture_arm(frame, &visible, &capture);
    }
    const optics_gfx_result submitted = optics_gfx_frame_submit(frame);
    if (submitted != OPTICS_GFX_OK)
        return translate(submitted);
    if (r != OPTICS_GFX_OK) {
        optics_gfx_frame_abandon(frame);
        return translate(r);
    }
    optics_gfx_present_trace trace = {.now_ns = portico_window_now_ns};
    if (timing) {
        timing->submitted = portico_window_now_ns();
        optics_gfx_frame_set_present_trace(frame, &trace);
    }
    if (commit) {
        optics_gfx_surface_get_info(p->surface, &info);
        commit->begin(commit->user, info.width, info.height);
    }
    r = optics_gfx_frame_present(frame);
    if (commit)
        commit->end(commit->user, r == OPTICS_GFX_OK);
    if (timing) {
        timing->queue_lock_ns = trace.queue_lock_ns;
        timing->wsi_ns = trace.wsi_ns;
    }
    if (r == OPTICS_GFX_OK) {
        portico_render__capture_write(p->surface, &capture);
        portico_render_present_record(&p->state, pkt);
        if (!p->threaded && pkt->snapshot)
            r = portico_render__ui_snapshot_activate(p->opts->ui, pkt->snapshot);
    } else if (!android && r == OPTICS_GFX_ERROR_SURFACE_LOST) {
        p->backing = (portico_render_backing){};
        const optics_gfx_result resize =
            optics_gfx_surface_resize(p->surface, window->width, window->height);
        p->state = (portico_render_present_state){};
        if (resize != OPTICS_GFX_OK)
            r = resize;
    }
    return translate(r);
}

int portico_render_run(const portico_render_opts *cfg) {
    if (!cfg)
        return 1;
    renderer p = {.opts = cfg,
                  .threaded = !cfg->prepare &&
                              (!cfg->ui || cfg->ui->snapshot_retain || !cfg->ui->snapshot_release)};
    const portico_window_presenter presenter = {
        .user = &p,
        .threaded = p.threaded,
        .has_content = cfg->record || cfg->prepare,
        /* A custom pass may derive its viewport from the GPU target.
         * Preserve its exact extent and the semantics of uncleared frames. */
        .crop_to_surface = !cfg->prepare && !cfg->no_clear,
        .configure = configure,
        .buffer_info = buffer_info,
        .detach = detach,
        .shutdown = shutdown_renderer,
        .publish = publish,
        .claim = claim,
        .draw = draw,
    };
    const portico_window_opts opts = {
        .title = cfg->title,
        .app_id = cfg->app_id,
        .width = cfg->width,
        .height = cfg->height,
        .dark = cfg->dark,
        .log_raw = cfg->log_raw,
        .client_side_decorations = cfg->client_side_decorations,
        .on_event = cfg->on_event,
        .user = cfg->user,
        .ui = cfg->ui ? &cfg->ui->window : nullptr,
        .presenter = &presenter,
    };
    return portico_window_run(&opts);
}
