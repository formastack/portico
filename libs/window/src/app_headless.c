/* Headless platform state, event folding and main-thread wakeups. */
#include <portico/window/headless.h>

#include "input/event_internal.h"
#include "input/platform_input.h"
#include "input/platform_text.h"
#include "platform_internal.h"
#include "ui_host.h"

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define HL_DEFAULT_W 800
#define HL_DEFAULT_H 600
#define HL_DEFAULT_DT (1.0f / 60.0f)

typedef struct hl_post_job {
    portico_window_main_thread_fn fn;
    void *user;
    struct hl_post_job *next;
} hl_post_job;

typedef struct hl_text {
    size_t len;
    unsigned refs;
    char utf8[];
} hl_text;

struct portico_window_headless {
    int32_t width;
    int32_t height;
    float scale;
    uint32_t px_width;
    uint32_t px_height;
    bool closed;
    bool started;
    bool need_full_damage;
    bool last_presented;
    bool anim_requested;
    bool mark_static;
    bool skip_render;
    uint32_t last_clear_color;
    uint64_t frame_count;
    uint64_t event_sequence;

    portico_window_headless_desc hooks;

    /* Pending input folded from pushed events since the previous step. */
    portico_window_input input;
    bool has_input_delta;
    bool has_size_delta;
    bool has_scale_delta;

    /* Local clipboard storage so headless copy/paste works self-contained. */
    hl_text *clipboard, *pending_paste;

    bool touch_active;
    uint32_t touch_id;

    /* Intrusive live-session list + per-session main-thread FIFO post queue
     * protected by g_hl_lock so worker threads can call portico_app_post(). */
    portico_window_headless *live_next;
    hl_post_job *post_head;
    hl_post_job *post_tail;
};

static _Thread_local portico_window_headless *g_active_hl = nullptr;
static _Thread_local portico_window_headless *g_thread_last_hl = nullptr;
static atomic_flag g_hl_lock = ATOMIC_FLAG_INIT;
static portico_window_headless *g_hl_live_head = nullptr;

static portico_window_headless *hl_enter(portico_window_headless *s) {
    portico_window_headless *prev = g_active_hl;
    g_active_hl = g_thread_last_hl = s;
    return prev;
}

static void hl_lock(void) {
    while (atomic_flag_test_and_set_explicit(&g_hl_lock, memory_order_acquire)) {
    }
}

static void hl_unlock(void) {
    atomic_flag_clear_explicit(&g_hl_lock, memory_order_release);
}

static void hl_register_live(portico_window_headless *s) {
    hl_lock();
    s->live_next = g_hl_live_head;
    g_hl_live_head = s;
    hl_unlock();
}

static hl_post_job *hl_unregister_live_and_take_posts(portico_window_headless *s) {
    hl_lock();
    portico_window_headless **pp = &g_hl_live_head;
    while (*pp) {
        if (*pp == s) {
            *pp = s->live_next;
            break;
        }
        pp = &(*pp)->live_next;
    }
    s->live_next = nullptr;
    hl_post_job *jobs = s->post_head;
    s->post_head = nullptr;
    s->post_tail = nullptr;
    hl_unlock();
    return jobs;
}

static hl_post_job *hl_take_posts(portico_window_headless *s) {
    hl_lock();
    hl_post_job *jobs = s->post_head;
    s->post_head = nullptr;
    s->post_tail = nullptr;
    hl_unlock();
    return jobs;
}

static void hl_run_posts(hl_post_job *jobs) {
    while (jobs) {
        hl_post_job *next = jobs->next;
        jobs->fn(jobs->user);
        free(jobs);
        jobs = next;
    }
}

static uint32_t hl_scaled_dim(int32_t logical, float scale) {
    const double s = (isfinite(scale) && scale > 0.0f) ? (double)scale : 1.0;
    double v = round((double)(logical > 0 ? logical : 1) * s);
    if (!isfinite(v) || v < 1.0)
        v = 1.0;
    if (v > (double)INT32_MAX)
        v = (double)INT32_MAX;
    return (uint32_t)v;
}

/* ------------------------------------------------------------------ */
/*  Active-session hooks shared with app.c and native backends         */
/* ------------------------------------------------------------------ */

bool portico_window_headless__active(void) {
    return g_active_hl != nullptr;
}

void portico_window_headless__close(void) {
    if (g_active_hl)
        g_active_hl->closed = true;
}

bool portico_window_headless__get_geometry(int32_t *out_width, int32_t *out_height) {
    if (!g_active_hl)
        return false;
    if (out_width)
        *out_width = g_active_hl->width;
    if (out_height)
        *out_height = g_active_hl->height;
    return true;
}

void portico_window_headless__request_animation_frame(void) {
    if (g_active_hl)
        g_active_hl->anim_requested = true;
}

void portico_window_headless__record_mark_static(void) {
    if (g_active_hl)
        g_active_hl->mark_static = true;
}

void portico_window_headless__request_frame_skip_render(void) {
    if (g_active_hl) {
        g_active_hl->skip_render = true;
        g_active_hl->anim_requested = true;
    }
}

static portico_window_headless *hl_find_live_locked(portico_window_headless *candidate) {
    if (!candidate)
        return nullptr;
    for (portico_window_headless *it = g_hl_live_head; it; it = it->live_next) {
        if (it == candidate)
            return it;
    }
    return nullptr;
}

int portico_window_headless__post_to_main_thread(portico_window_main_thread_fn fn, void *user) {
    if (!fn)
        return -1;
    hl_post_job *job = malloc(sizeof *job);
    if (!job)
        return -1;
    job->fn = fn;
    job->user = user;
    job->next = nullptr;

    hl_lock();
    /* Never redirect a callback from a retiring session. A worker without
     * a thread-local binding may only post to an unambiguous target. */
    portico_window_headless *target =
        hl_find_live_locked(g_active_hl ? g_active_hl : g_thread_last_hl);
    if (!g_active_hl && !target && g_hl_live_head && !g_hl_live_head->live_next)
        target = g_hl_live_head;
    if (!target) {
        hl_unlock();
        free(job);
        return -1;
    }
    if (target->post_tail)
        target->post_tail->next = job;
    else
        target->post_head = job;
    target->post_tail = job;
    hl_unlock();
    return 0;
}

/* ------------------------------------------------------------------ */
/*  Self-contained clipboard service for the UI host                   */
/* ------------------------------------------------------------------ */

static void hl_release_text(hl_text *text) {
    if (text && !--text->refs)
        free(text);
}

static void hl_clip_set_text(const char *utf8, size_t len, void *user) {
    portico_window_headless *s = user;
    hl_text *copy = nullptr;
    if (utf8 && len) {
        if (len > SIZE_MAX - sizeof *copy - 1)
            return;
        copy = malloc(sizeof *copy + len + 1);
        if (!copy)
            return;
        copy->refs = 1;
        copy->len = len;
        memcpy(copy->utf8, utf8, len);
        copy->utf8[len] = '\0';
    }
    hl_release_text(s->clipboard);
    s->clipboard = copy;
}

static void hl_clip_request_text(void *user) {
    /* Snapshot the selection now. Deliver the latest request between
     * frames, even if a later copy replaces the clipboard. */
    portico_window_headless *s = user;
    hl_release_text(s->pending_paste);
    s->pending_paste = s->clipboard;
    if (s->pending_paste)
        ++s->pending_paste->refs;
}

static portico_window_headless_frame hl_frame(portico_window_headless *s) {
    return (portico_window_headless_frame){.width = s->px_width,
                                           .height = s->px_height,
                                           .scale = s->scale,
                                           .full_damage = s->need_full_damage,
                                           .input = &s->input};
}
PORTICO_WINDOW_API bool portico_window_headless_create(const portico_window_headless_desc *desc,
                                                       portico_window_headless **out) {
    if (!out)
        return false;
    *out = nullptr;
    if (!desc)
        return false;

    portico_window_headless *s = calloc(1u, sizeof *s);
    if (!s)
        return false;

    s->width = desc->width > 0 ? desc->width : HL_DEFAULT_W;
    s->height = desc->height > 0 ? desc->height : HL_DEFAULT_H;
    s->scale = (isfinite(desc->scale) && desc->scale > 0.0f) ? desc->scale : 1.0f;

    s->px_width = hl_scaled_dim(s->width, s->scale);
    s->px_height = hl_scaled_dim(s->height, s->scale);
    s->hooks = *desc;

    s->need_full_damage = true;

    portico_window_headless *prev = hl_enter(s);
    hl_register_live(s);

    const portico_window_ui_services services = {.clipboard_set_text = hl_clip_set_text,
                                                 .clipboard_request_text = hl_clip_request_text,
                                                 .user = s};
    const portico_window_headless_frame frame = hl_frame(s);
    if (desc->start && !desc->start(s->hooks.user, &frame, &services)) {
        g_active_hl = prev;
        portico_window_headless_destroy(s);
        *out = nullptr;
        return false;
    }
    s->started = true;
    g_thread_last_hl = s;
    g_active_hl = prev;
    *out = s;
    return true;
}

PORTICO_WINDOW_API void portico_window_headless_destroy(portico_window_headless *s) {
    if (!s)
        return;

    /* Unregister from the live post list before teardown so worker threads
     * posting late get -1 cleanly instead of enqueuing into a dying session. */
    if (g_thread_last_hl == s)
        g_thread_last_hl = nullptr;
    hl_post_job *jobs = hl_unregister_live_and_take_posts(s);

    portico_window_headless *prev = g_active_hl;
    g_active_hl = s;

    /* Every accepted callback owns its user data, including work posted
     * during a failed start. Drain before the host's stop callback. */
    hl_run_posts(jobs);
    if (s->started && s->hooks.stop)
        s->hooks.stop(s->hooks.user);
    g_active_hl = prev;
    if (g_thread_last_hl == s)
        g_thread_last_hl = nullptr;

    hl_release_text(s->pending_paste);
    hl_release_text(s->clipboard);
    free(s);
}

static void hl_cancel_touch(portico_window_headless *s) {
    if (!s->touch_active)
        return;
    s->touch_active = false;
    s->has_input_delta = true;
    s->input.pointer_kind = PORTICO_WINDOW_POINTER_TOUCH;
    s->input.cursor = (portico_window_point){-1.0e9f, -1.0e9f};
    s->input.mouse_released[PORTICO_WINDOW_BUTTON_LEFT] = true;
    s->input.mouse_down[PORTICO_WINDOW_BUTTON_LEFT] = false;
    s->input.mouse_pressed[PORTICO_WINDOW_BUTTON_LEFT] = false;
}

PORTICO_WINDOW_API bool portico_window_headless_push_event(portico_window_headless *s,
                                                           const portico_window_event *in_ev) {
    if (!s || !in_ev || in_ev->type == PORTICO_WINDOW_EVENT_NONE ||
        in_ev->type > PORTICO_WINDOW_EVENT_POINTER_DELTA)
        return false;

    portico_window_event ev = *in_ev;

    portico_window_headless *prev = hl_enter(s);
    bool survived = portico_window__event_seam_emit_with(s->hooks.on_event, s->hooks.user,
                                                         &s->event_sequence, &ev);
    if (!survived) {
        if (in_ev->type == PORTICO_WINDOW_EVENT_TOUCH && in_ev->touch.id == s->touch_id &&
            (in_ev->touch.phase == PORTICO_WINDOW_TOUCH_UP ||
             in_ev->touch.phase == PORTICO_WINDOW_TOUCH_CANCEL))
            hl_cancel_touch(s);
        g_active_hl = prev;
        return false;
    }

    s->has_input_delta = true;

    switch (ev.type) {
    case PORTICO_WINDOW_EVENT_POINTER_ENTER:
    case PORTICO_WINDOW_EVENT_POINTER_MOVE:
        s->input.cursor = (portico_window_point){ev.pointer.x, ev.pointer.y};
        s->input.pointer_kind = PORTICO_WINDOW_POINTER_MOUSE;
        break;
    case PORTICO_WINDOW_EVENT_POINTER_LEAVE:
        s->input.cursor = (portico_window_point){-1.0e9f, -1.0e9f};
        s->input.pointer_kind = PORTICO_WINDOW_POINTER_MOUSE;
        break;
    case PORTICO_WINDOW_EVENT_POINTER_BUTTON:
        s->input.cursor = (portico_window_point){ev.button.x, ev.button.y};
        s->input.pointer_kind = PORTICO_WINDOW_POINTER_MOUSE;
        if (ev.button.button >= 0 && ev.button.button < PORTICO_WINDOW_BUTTON_COUNT) {
            s->input.mouse_down[ev.button.button] = ev.button.pressed;
            if (ev.button.pressed)
                s->input.mouse_pressed[ev.button.button] = true;
            else
                s->input.mouse_released[ev.button.button] = true;
        }
        break;
    case PORTICO_WINDOW_EVENT_TOUCH: {
        /* Contact identity, primary status and phase come from the device.
         * Only a surviving primary DOWN starts pointer emulation. */
        const portico_window_event_touch touch =
            in_ev->type == PORTICO_WINDOW_EVENT_TOUCH ? in_ev->touch : ev.touch;
        if (touch.phase == PORTICO_WINDOW_TOUCH_DOWN && touch.primary && !s->touch_active) {
            s->touch_active = true;
            s->touch_id = touch.id;
            s->input.mouse_down[PORTICO_WINDOW_BUTTON_LEFT] = true;
            s->input.mouse_pressed[PORTICO_WINDOW_BUTTON_LEFT] = true;
        }
        if (!s->touch_active || touch.id != s->touch_id)
            break;
        if (touch.phase == PORTICO_WINDOW_TOUCH_CANCEL) {
            hl_cancel_touch(s);
            break;
        }
        s->input.pointer_kind = PORTICO_WINDOW_POINTER_TOUCH;
        s->input.cursor = (portico_window_point){ev.touch.x, ev.touch.y};
        if (touch.phase == PORTICO_WINDOW_TOUCH_UP) {
            s->touch_active = false;
            s->input.mouse_down[PORTICO_WINDOW_BUTTON_LEFT] = false;
            s->input.mouse_released[PORTICO_WINDOW_BUTTON_LEFT] = true;
        }
        break;
    }
    case PORTICO_WINDOW_EVENT_SCROLL:
        if (ev.scroll.continuous) {
            s->input.scroll_pixels_x += ev.scroll.dx;
            s->input.scroll_pixels_y += ev.scroll.dy;
        } else {
            s->input.scroll_x += ev.scroll.dx;
            s->input.scroll_y += ev.scroll.dy;
        }
        break;
    case PORTICO_WINDOW_EVENT_KEY:
        s->input.mods = ev.keyboard.mods;
        if (ev.keyboard.key != 0) {
            portico_window_fold_key(s->input.keys, &s->input.key_count, &s->input.key_state,
                                    ev.keyboard);
        }
        break;
    case PORTICO_WINDOW_EVENT_MODIFIERS:
        s->input.mods = ev.modifiers.mods;
        break;
    case PORTICO_WINDOW_EVENT_TEXT_COMMIT:
        if (ev.text.utf8 && ev.text.len > 0) {
            portico_window_utf8_append(s->input.text_utf8, sizeof s->input.text_utf8, ev.text.utf8,
                                       ev.text.len);
        }
        break;
    case PORTICO_WINDOW_EVENT_PREEDIT:
        ev.preedit = portico_window_fold_preedit(s->input.preedit_utf8, ev.preedit);
        s->input.preedit_cursor = ev.preedit.cursor;
        s->input.preedit_sel_lo = ev.preedit.sel_lo;
        s->input.preedit_sel_hi = ev.preedit.sel_hi;
        break;
    case PORTICO_WINDOW_EVENT_IME_DELETE:
        s->input.ime_delete_before += ev.ime_delete.before;
        s->input.ime_delete_after += ev.ime_delete.after;
        break;
    case PORTICO_WINDOW_EVENT_TABLET:
        s->input.cursor = (portico_window_point){ev.tablet.x, ev.tablet.y};
        s->input.pointer_kind =
            ev.tablet.proximity ? PORTICO_WINDOW_POINTER_PEN : PORTICO_WINDOW_POINTER_MOUSE;
        s->input.pen_active = ev.tablet.proximity && ev.tablet.pressure > 0.0f;
        s->input.pen_pressure = ev.tablet.pressure;
        s->input.pen_eraser = ev.tablet.eraser;
        break;
    case PORTICO_WINDOW_EVENT_DND:
        if (ev.dnd.text && ev.dnd.len > 0) {
            portico_window__ui_drop(s->hooks.ui, ev.dnd.text, ev.dnd.len,
                                    (portico_window_point){ev.dnd.x, ev.dnd.y});
        }
        break;
    case PORTICO_WINDOW_EVENT_RESIZE:
        if (ev.resize.width > 0 && ev.resize.height > 0) {
            const uint32_t w =
                ev.resize.width <= (uint32_t)INT32_MAX ? ev.resize.width : (uint32_t)INT32_MAX;
            const uint32_t h =
                ev.resize.height <= (uint32_t)INT32_MAX ? ev.resize.height : (uint32_t)INT32_MAX;
            s->width = (int32_t)w;
            s->height = (int32_t)h;
            s->has_size_delta = true;
        }
        break;
    case PORTICO_WINDOW_EVENT_SCALE:
        if (isfinite(ev.scale.scale) && ev.scale.scale > 0.0f) {
            s->scale = ev.scale.scale;
            s->has_scale_delta = true;
        }
        break;
    case PORTICO_WINDOW_EVENT_FOCUS:
        if (!ev.focus.focused) {
            hl_cancel_touch(s);
            portico_window_clear_held_keys(&s->input.key_state, &s->input.mods);
        }
        break;
    case PORTICO_WINDOW_EVENT_CLOSE:
        s->closed = true;
        break;
    case PORTICO_WINDOW_EVENT_NONE:
    default:
        break;
    }

    g_active_hl = prev;
    return true;
}

static void hl_clear_edge_input(portico_window_headless *s) {
    memset(s->input.mouse_pressed, 0, sizeof s->input.mouse_pressed);
    memset(s->input.mouse_released, 0, sizeof s->input.mouse_released);
    if (s->input.pointer_kind == PORTICO_WINDOW_POINTER_TOUCH &&
        !s->input.mouse_down[PORTICO_WINDOW_BUTTON_LEFT]) {
        s->input.cursor = (portico_window_point){-1.0e9f, -1.0e9f};
    }
    s->input.scroll_x = 0.0f;
    s->input.scroll_y = 0.0f;
    s->input.scroll_pixels_x = 0.0f;
    s->input.scroll_pixels_y = 0.0f;
    s->input.text_utf8[0] = '\0';
    s->input.key_count = 0u;
    s->input.key_state.overflowed = false;
    s->input.ime_delete_before = 0u;
    s->input.ime_delete_after = 0u;
    s->has_input_delta = false;
}

PORTICO_WINDOW_API bool portico_window_headless_step(portico_window_headless *s, float dt_seconds) {
    if (!s)
        return false;

    portico_window_headless *prev = hl_enter(s);

    /* Drain any cross-thread callbacks posted via portico_app_post /
     * portico_window_post_to_main_thread before building this frame. */
    hl_post_job *jobs = hl_take_posts(s);
    const bool had_posted = jobs != nullptr;
    hl_run_posts(jobs);

    if (s->pending_paste) {
        hl_text *paste = s->pending_paste;
        s->pending_paste = nullptr;
        s->has_input_delta = true;
        portico_window__ui_paste(s->hooks.ui, paste->utf8, paste->len);
        hl_release_text(paste);
    }

    if (s->has_size_delta || s->has_scale_delta) {
        if (s->has_scale_delta)
            portico_window__ui_set_scale(s->hooks.ui, s->scale);

        s->px_width = hl_scaled_dim(s->width, s->scale);
        s->px_height = hl_scaled_dim(s->height, s->scale);
        s->need_full_damage = true;
        s->has_size_delta = false;
        s->has_scale_delta = false;
    }

    s->anim_requested = false;
    s->mark_static = false;
    s->skip_render = false;

    s->input.display_size = (portico_window_point){(float)s->width, (float)s->height};
    s->input.dt_seconds = (isfinite(dt_seconds) && dt_seconds > 0.0f) ? dt_seconds : HL_DEFAULT_DT;

    portico_window_ui_frame report;
    portico_window__ui_frame(s->hooks.ui, &s->input, &report);
    if (report.clear_color != s->last_clear_color)
        s->need_full_damage = true;

    const bool had_input = s->has_input_delta;

    const bool allow_static = s->mark_static && !s->anim_requested;
    const bool can_skip = (allow_static || s->skip_render) && !s->need_full_damage && !had_input &&
                          !had_posted && !report.damaged && s->hooks.allow_skip;
    if (can_skip) {

        hl_clear_edge_input(s);
        s->last_presented = false;
        s->frame_count++;
        g_active_hl = prev;
        return true;
    }

    portico_window_headless_frame frame = hl_frame(s);
    frame.clear_color = report.clear_color;
    bool ok = !s->hooks.frame || s->hooks.frame(s->hooks.user, &frame);
    hl_clear_edge_input(s);
    s->last_presented = ok;
    s->need_full_damage = !ok;
    if (ok) {
        s->last_clear_color = report.clear_color;
        ++s->frame_count;
    }
    g_active_hl = prev;
    return ok;
}
PORTICO_WINDOW_API bool portico_window_headless_pixel_size(const portico_window_headless *s,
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

PORTICO_WINDOW_API bool portico_window_headless_is_closed(const portico_window_headless *s) {
    return !s || s->closed;
}

PORTICO_WINDOW_API uint64_t portico_window_headless_frame_count(const portico_window_headless *s) {
    return s ? s->frame_count : 0u;
}

PORTICO_WINDOW_API bool portico_window_headless_last_presented(const portico_window_headless *s) {
    return s && s->last_presented;
}

PORTICO_WINDOW_API void portico_window_headless_a11y_walk(const portico_window_headless *s,
                                                          portico_window_a11y_visit_fn visit,
                                                          void *visit_user) {
    if (!s || !s->hooks.ui || !s->hooks.ui->a11y_walk || !visit)
        return;
    portico_window_headless *prev = hl_enter((portico_window_headless *)s);
    s->hooks.ui->a11y_walk(s->hooks.ui->user, visit, visit_user);
    g_active_hl = prev;
}

PORTICO_WINDOW_API void portico_window_headless_a11y_activate(portico_window_headless *s,
                                                              portico_window_node_id id) {
    if (!s || !s->hooks.ui || !s->hooks.ui->a11y_activate)
        return;
    portico_window_headless *prev = hl_enter(s);
    s->hooks.ui->a11y_activate(s->hooks.ui->user, id);
    g_active_hl = prev;
}

PORTICO_WINDOW_API void portico_window_headless_a11y_focus(portico_window_headless *s,
                                                           portico_window_node_id id) {
    if (!s || !s->hooks.ui || !s->hooks.ui->a11y_focus)
        return;
    portico_window_headless *prev = hl_enter(s);
    s->hooks.ui->a11y_focus(s->hooks.ui->user, id);
    g_active_hl = prev;
}
