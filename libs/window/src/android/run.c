/* NativeActivity's glue owns the OS callbacks. android_main runs the window
 * loop on the glue looper and must keep pumping it until APP_CMD_DESTROY,
 * even if device initialization failed or the host requested a close. */
#include "a11y/a11y_prefs_internal.h"
#include "android/a11y_prefs.h"
#include "android/accessibility.h"
#include "android/back.h"
#include "android/clipboard.h"
#include "android/ime.h"
#include "android/jni_scope.h"
#include "android/keyboard.h"
#include "android/presenter.h"
#include "android/recovery.h"
#include "android/services.h"
#include "android/touch.h"
#include "frame/display_pacer.h"
#include "input/event_internal.h"
#include "input/platform_input.h"
#include "platform_internal.h"
#include "platform_wakeup.h"
#include "ui_host.h"
#include <portico/window/a11y.h>
#include <stdlib.h>
#include <string.h>

#include <portico/window/android.h>
#include <portico/window/state.h>

#include <android/choreographer.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <limits.h>
#include <math.h>

typedef struct android_window {
    struct android_app *app;
    portico_window_android_opts binding;
    android_recovery recovery;
    android_presenter presenter;
    AChoreographer *clock;
    portico_window_pacer pacer;
    portico_window_accum input;
    portico_window_point size;
    float scale;
    android_contacts contacts;
    android_keyboard keyboard;
    android_clipboard clipboard;
    ARect content;
    bool ui_started, started, closing, failed;
    bool resumed, focused, drawable, check_extent, resize, repaint, input_changed;
    bool keep_screen_on, immersive;
    bool animate, pulse_pending;
    portico_window_frame_policy frame_policy;
    int64_t pulse_ns, last_ns, wake_ns;
} android_window;

static thread_local portico_window_android_opts bound;
static thread_local android_window *active;

static void kick(void *user) {
    ALooper_wake(user);
}

bool android_services_wake(void) {
    android_window *w = active;
    if (!w || !w->ui_started || !w->focused || !w->resumed || !w->drawable || w->closing)
        return false;
    w->input_changed = w->repaint = true;
    return true;
}

void portico_window_android_bind(const portico_window_android_opts *opts) {
    bound = opts ? *opts : (portico_window_android_opts){};
}

bool portico_window_android_set_keep_screen_on(bool enabled) {
    android_window *w = active;
    if (!w || (enabled && (!w->resumed || w->closing)))
        return false;
    if (w->keep_screen_on != enabled) {
        ANativeActivity_setWindowFlags(w->app->activity, enabled ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0,
                                       enabled ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON);
        w->keep_screen_on = enabled;
    }
    return true;
}

bool portico_window_android_set_immersive(bool enabled) {
    android_window *w = active;
    if (!w || (enabled && (!w->resumed || w->closing)))
        return false;
    if (w->immersive == enabled)
        return true;
    android_jni_scope scope;
    ANativeActivity *activity = w->app->activity;
    JNIEnv *env = android_jni_open(activity, &scope);
    if (!env)
        return false;
    jclass cls = (*env)->GetObjectClass(env, activity->clazz);
    jmethodID method = cls ? (*env)->GetMethodID(env, cls, "updateImmersive", "(Z)V") : nullptr;
    if (method)
        (*env)->CallVoidMethod(env, activity->clazz, method, (jboolean)enabled);
    const bool ok = method && !(*env)->ExceptionCheck(env);
    android_jni_close(&scope);
    if (ok)
        w->immersive = enabled;
    return ok;
}

bool portico_window_android_content_rect(portico_window_rect *out) {
    if (!out || !active || !active->drawable || !active->presenter.attached || active->scale <= 0)
        return false;
    const ARect rect = active->content;
    const float x = fmaxf(0.0f, (float)rect.left / active->scale);
    const float y = fmaxf(0.0f, (float)rect.top / active->scale);
    const float right = fminf(active->size.x, (float)rect.right / active->scale);
    const float bottom = fminf(active->size.y, (float)rect.bottom / active->scale);
    if (right <= x || bottom <= y)
        return false;
    *out = (portico_window_rect){x, y, right - x, bottom - y};
    return true;
}

void portico_window_request_animation_frame_android(void) {
    if (active)
        active->animate = true;
}

void portico_window_schedule_wake_ms_android(uint32_t delay_ms) {
    if (active)
        active->wake_ns =
            portico_window_wake_merge(active->wake_ns, portico_window_now_ns(), delay_ms);
}

void portico_window_set_frame_policy_android(portico_window_frame_policy policy) {
    if (active)
        active->frame_policy = policy;
}

bool portico_window_get_native_surface_android(portico_window_surface *out) {
    if (!active || !active->presenter.attached || !active->presenter.native.window)
        return false;
    *out = active->presenter.native;
    out->scale = active->scale;
    return true;
}

void portico_window_close(void) {
    if (portico_window_headless__active()) {
        portico_window_headless__close();
    } else if (active && !active->closing) {
        active->closing = true;
        ANativeActivity_finish(active->app->activity);
    }
}

bool portico_window_get_geometry(int32_t *width, int32_t *height) {
    if (portico_window_headless__active())
        return portico_window_headless__get_geometry(width, height);
    if (!active || !active->presenter.attached)
        return false;
    if (width)
        *width = (int32_t)ceilf(active->size.x);
    if (height)
        *height = (int32_t)ceilf(active->size.y);
    return true;
}

portico_window_state portico_window_get_state(void) {
    return (portico_window_state){.activated = active && active->focused};
}

portico_window_color_scheme portico_window_query_system_color_scheme(void) {
    if (!active)
        return PORTICO_WINDOW_COLOR_SCHEME_NO_PREFERENCE;
    switch (AConfiguration_getUiModeNight(active->app->config)) {
    case ACONFIGURATION_UI_MODE_NIGHT_YES:
        return PORTICO_WINDOW_COLOR_SCHEME_PREFER_DARK;
    case ACONFIGURATION_UI_MODE_NIGHT_NO:
        return PORTICO_WINDOW_COLOR_SCHEME_PREFER_LIGHT;
    default:
        return PORTICO_WINDOW_COLOR_SCHEME_NO_PREFERENCE;
    }
}

bool portico_window_system_prefers_dark(void) {
    return portico_window_query_system_color_scheme() != PORTICO_WINDOW_COLOR_SCHEME_PREFER_LIGHT;
}

size_t portico_window_query_system_locale(char *out, size_t capacity) {
    if (!active || !out || capacity < 3)
        return 0;
    AConfiguration_getLanguage(active->app->config, out);
    out[2] = '\0';
    if (!out[0])
        return 0;
    if (capacity >= 6) {
        AConfiguration_getCountry(active->app->config, out + 3);
        if (out[3]) {
            out[2] = '-';
            out[5] = '\0';
            return 5;
        }
    }
    return 2;
}

void android_log_failure(const char *stage, portico_window_result result) {
    if (result == PORTICO_WINDOW_DEVICE_LOST) {
        __android_log_print(ANDROID_LOG_ERROR, "Portico", "%s failed (PORTICO_WINDOW_DEVICE_LOST)",
                            stage);
        return;
    }
    __android_log_print(result == PORTICO_WINDOW_FAILED ? ANDROID_LOG_ERROR : ANDROID_LOG_WARN,
                        "Portico", "%s returned %u", stage, (unsigned)result);
}

static float density(const android_window *w) {
    const int dpi = AConfiguration_getDensity(w->app->config);
    return dpi > 0 && dpi < ACONFIGURATION_DENSITY_ANY ? (float)dpi / ACONFIGURATION_DENSITY_MEDIUM
                                                       : 1.0f;
}

static void detach(android_window *w) {
    android_presenter *p = &w->presenter;
    if (!p->attached)
        return;
    android_presenter_stop(p);

    const portico_window_result idle = output_detach(p->opts);
    p->attached = false;
    const portico_window_result result = android_detach_result(atomic_load(&p->error), idle);
    atomic_store(&p->error, result);
    __android_log_print(ANDROID_LOG_INFO, "Portico", "surface detached generation=%u",
                        p->generation);
}

static portico_window_result shutdown_device(android_window *w) {
    android_presenter *p = &w->presenter;
    const portico_window_opts *cfg = p->opts;
    detach(w);

    output_shutdown(cfg);
    w->started = w->ui_started = false;
    return atomic_exchange(&p->error, PORTICO_WINDOW_OK);
}

static void update_geometry(android_window *w) {
    const android_presenter *p = &w->presenter;
    const portico_window_opts *cfg = p->opts;

    const float scale = density(w);
    const bool swapped = (p->buffer.quarter_turns & 1u) != 0;
    w->size.x = (float)(swapped ? p->buffer.height : p->buffer.width) / scale;
    w->size.y = (float)(swapped ? p->buffer.width : p->buffer.height) / scale;
    if (w->scale != scale) {
        w->scale = scale;
        portico_window_emit_scale(scale);
        if (w->ui_started)
            portico_window__ui_set_scale(cfg->ui, scale);
    }
    portico_window_emit_resize((uint32_t)ceilf(w->size.x), (uint32_t)ceilf(w->size.y));
}

static portico_window_result configure(android_window *w, uint32_t width, uint32_t height) {
    android_presenter *p = &w->presenter;
    const portico_window_opts *cfg = p->opts;

    if (p->attached) {
        android_presenter_stop(p);
        /* A draw may have completed after wait_ms checked the worker.
         * Handle its result before restarting the presentation thread. */
        const portico_window_result result = atomic_load(&p->error);
        if (result != PORTICO_WINDOW_OK)
            return result;
    }
    p->native = (portico_window_surface){.kind = PORTICO_WINDOW_SURFACE_ANDROID,
                                         .window = w->app->window,
                                         .width = width,
                                         .height = height,
                                         .scale = density(w)};
    const portico_window_ui_services services =
        android_clipboard_services(&w->clipboard, w->app->activity);
    if (!p->attached || cfg->presenter) {
        portico_window_result r = output_attach(cfg, &p->native, &services,
                                                cfg->dark || portico_window_system_prefers_dark());
        if (r != PORTICO_WINDOW_OK)
            return r;
    }
    p->attached = true;
    if (w->closing)
        return PORTICO_WINDOW_OK;
    p->buffer = cfg->presenter && cfg->presenter->buffer_info
                    ? cfg->presenter->buffer_info(cfg->presenter->user)
                    : (portico_window_buffer_info){width, height, 0};
    ++p->generation;
    update_geometry(w);
    __android_log_print(ANDROID_LOG_INFO, "Portico",
                        "surface attached generation=%u extent=%ux%u rotation=%u scale=%.3f",
                        p->generation, p->buffer.width, p->buffer.height,
                        90u * p->buffer.quarter_turns, w->scale);
    if (!w->started) {
        w->ui_started = true;
        const portico_window_a11y_prefs prefs = portico_window_a11y_prefs_query();
        portico_window__ui_set_a11y_prefs(cfg->ui, &prefs);
        w->started = true;
    }
    android_presenter_start(p);
    w->resize = false;
    w->repaint = true;
    return PORTICO_WINDOW_OK;
}

static void cancel_touch(android_window *w) {
    if (w->contacts.count) {
        android_cancel_contacts(&w->contacts, &w->input);
        w->input_changed = true;
    }
}

static void cancel_input(android_window *w) {
    if (w->binding.on_input_cancel)
        w->binding.on_input_cancel(w->binding.user);
    cancel_touch(w);
    android_back_focus(false);
    android_ime_cancel();
    portico_window_android_keyboard_reset(&w->keyboard);
    android_discard_input(&w->input);
    w->clipboard.allow = w->clipboard.pending = false;
}

static void pause_activity(android_window *w) {
    const bool resumed = w->resumed;
    w->resumed = false;
    (void)portico_window_android_set_keep_screen_on(false);
    (void)portico_window_android_set_immersive(false);
    w->last_ns = 0;
    /* End captured gestures before the host suspends its input handlers. */
    cancel_input(w);
    if (resumed)
        portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_PAUSED);
}

static portico_window_pointer_kind android_motion_pointer_kind(const AInputEvent *event,
                                                               size_t index) {
    switch (AMotionEvent_getToolType(event, index)) {
    case AMOTION_EVENT_TOOL_TYPE_STYLUS:
    case AMOTION_EVENT_TOOL_TYPE_ERASER:
        return PORTICO_WINDOW_POINTER_PEN;
    case AMOTION_EVENT_TOOL_TYPE_MOUSE:
        return PORTICO_WINDOW_POINTER_MOUSE;
    default:
        return PORTICO_WINDOW_POINTER_TOUCH;
    }
}

static int32_t input(struct android_app *app, AInputEvent *event) {
    android_window *w = active;
    if (!w->focused || !w->resumed || !w->drawable || w->closing)
        return 0;

    if (w->binding.on_input && w->binding.on_input(w->binding.user, event)) {
        w->input_changed = true;
        return 1;
    }
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        const bool handled =
            portico_window_android_key(&w->keyboard, &w->input, app->activity, event);
        w->input_changed |= handled;
        return handled;
    }
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION)
        return 0;
    const int action = AMotionEvent_getAction(event);
    const int kind = action & AMOTION_EVENT_ACTION_MASK;
    /* A density change and this event can be in the same looper batch. */
    const float scale = density(w);
    if (kind == AMOTION_EVENT_ACTION_HOVER_MOVE || kind == AMOTION_EVENT_ACTION_HOVER_ENTER) {
        if (AMotionEvent_getPointerCount(event) > 0) {
            const portico_window_pointer_kind pkind = android_motion_pointer_kind(event, 0);
            portico_window_emit_pointer_with_kind(
                &w->input,
                kind == AMOTION_EVENT_ACTION_HOVER_ENTER ? PORTICO_WINDOW_EVENT_POINTER_ENTER
                                                         : PORTICO_WINDOW_EVENT_POINTER_MOVE,
                AMotionEvent_getX(event, 0) / scale, AMotionEvent_getY(event, 0) / scale, pkind);
            w->input_changed = true;
            return 1;
        }
        return 0;
    }
    if (kind == AMOTION_EVENT_ACTION_HOVER_EXIT) {
        if (AMotionEvent_getPointerCount(event) > 0) {
            const portico_window_pointer_kind pkind = android_motion_pointer_kind(event, 0);
            portico_window_emit_pointer_with_kind(&w->input, PORTICO_WINDOW_EVENT_POINTER_LEAVE,
                                                  -1e9, -1e9, pkind);
            w->input_changed = true;
            return 1;
        }
        return 0;
    }
    portico_window_touch_phase phase;
    switch (kind) {
    case AMOTION_EVENT_ACTION_DOWN:
        cancel_touch(w);
        android_ime_request_show();
        [[fallthrough]];
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
        phase = PORTICO_WINDOW_TOUCH_DOWN;
        break;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_POINTER_UP:
        phase = PORTICO_WINDOW_TOUCH_UP;
        break;
    case AMOTION_EVENT_ACTION_MOVE:
        phase = PORTICO_WINDOW_TOUCH_MOVE;
        break;
    case AMOTION_EVENT_ACTION_CANCEL:
        cancel_touch(w);
        return 1;
    default:
        return 0;
    }
    const size_t count = AMotionEvent_getPointerCount(event);
    const size_t changed = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                           AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
    for (size_t i = 0; i < count; ++i) {
        if (phase != PORTICO_WINDOW_TOUCH_MOVE && i != changed)
            continue;
        const portico_window_pointer_kind pkind = android_motion_pointer_kind(event, i);
        android_touch_with_kind(&w->contacts, &w->input,
                                (portico_window_event_touch){
                                    .id = (uint32_t)AMotionEvent_getPointerId(event, i),
                                    .phase = phase,
                                    .primary = kind == AMOTION_EVENT_ACTION_DOWN,
                                    .x = AMotionEvent_getX(event, i) / scale,
                                    .y = AMotionEvent_getY(event, i) / scale,
                                    .pressure = AMotionEvent_getPressure(event, i),
                                },
                                pkind);
    }
    w->input_changed = true;
    return 1;
}

static void command(struct android_app *app, int32_t cmd) {
    android_window *w = active;
    switch (cmd) {
    case APP_CMD_SAVE_STATE:
        if (w->binding.save_state) {
            size_t size = 0;
            const void *bytes = w->binding.save_state(&size, w->binding.user);
            /* Glue frees the old state before this command, and owns the
             * copy until handing it to NativeActivity. */
            if (bytes && size && size <= PORTICO_WINDOW_ANDROID_MAX_STATE_SIZE &&
                (app->savedState = malloc(size))) {
                memcpy(app->savedState, bytes, size);
                app->savedStateSize = size;
            }
        }
        break;
    case APP_CMD_INPUT_CHANGED:
        /* The old queue can disappear without a final UP or focus loss. */
        if (!app->inputQueue) {
            cancel_input(w);
            w->repaint = true;
        }
        break;
    case APP_CMD_INIT_WINDOW:
        android_reset_wsi_budget(&w->recovery);
        w->drawable = app->window != nullptr;
        w->resize = true;
        break;
    case APP_CMD_TERM_WINDOW:
        /* native_app_glue acknowledges destruction as soon as we return. */
        w->drawable = false;
        cancel_input(w);
        detach(w);
        break;
    case APP_CMD_RESUME:
        if (w->closing)
            break;
        if (!w->resumed) {
            w->resumed = true;
            portico_window_emit_lifecycle(PORTICO_WINDOW_EVENT_RESUMED);
        }
        android_a11y_prefs_sync(app->activity, true);
        w->check_extent = w->repaint = true;
        break;
    case APP_CMD_PAUSE:
    case APP_CMD_STOP:
        pause_activity(w);
        break;
    case APP_CMD_GAINED_FOCUS:
    case APP_CMD_LOST_FOCUS:
        w->focused = cmd == APP_CMD_GAINED_FOCUS;
        if (!w->focused)
            cancel_input(w);
        portico_window_emit_focus(w->focused);
        w->repaint = true;
        break;
    case APP_CMD_CONFIG_CHANGED:
        android_a11y_prefs_sync(app->activity, true);
        if (w->ui_started) {
            portico_window__ui_set_color_scheme(w->presenter.opts->ui,
                                                portico_window_query_system_color_scheme());
        }
        [[fallthrough]];
    case APP_CMD_WINDOW_RESIZED:
        cancel_touch(w);
        w->check_extent = w->repaint = true;
        break;
    case APP_CMD_CONTENT_RECT_CHANGED:
        /* native_app_glue updates the rectangle on the Activity thread. */
        pthread_mutex_lock(&app->mutex);
        w->content = app->contentRect;
        pthread_mutex_unlock(&app->mutex);
        [[fallthrough]];
    case APP_CMD_WINDOW_REDRAW_NEEDED:
        w->check_extent = w->repaint = true;
        break;
    case APP_CMD_LOW_MEMORY:
        if (!w->resumed) {
            detach(w);
            w->resize = true;
        }
        if (w->ui_started)
            portico_window__ui_quiesce(w->presenter.opts->ui);
        break;
    case APP_CMD_DESTROY:
        w->closing = true;
        pause_activity(w);
        portico_window_emit_close();
        break;
    }
}

static portico_window_result publish(android_window *w, uint32_t clear_color,
                                     const portico_window_input *input) {
    android_presenter *p = &w->presenter;
    p->native.scale = w->scale;
    const portico_window_ticket ticket = {.surface = p->native,
                                          .width = (int32_t)ceilf(w->size.x),
                                          .height = (int32_t)ceilf(w->size.y),
                                          .clear_color = clear_color,
                                          .forced = w->repaint};
    portico_window_result r = android_presenter_publish(p, &ticket, input);
    if (r == PORTICO_WINDOW_OK && p->opts->ui)
        android_accessibility_update(p->opts->ui, w->scale);
    return r;
}

static void on_pulse(int64_t time_ns, void *user) {
    /* No stack pointer escapes. A pending one-shot may outlive a window. */
    if (active) {
        active->pulse_pending = false;
        active->pulse_ns = time_ns;
    }
}

static void request_pulse(android_window *w) {
    if (w->clock && !w->pulse_pending) {
        w->pulse_pending = true;
        AChoreographer_postFrameCallback64(w->clock, on_pulse, nullptr);
    }
}

static portico_window_result tick(android_window *w, int64_t *wait_ns) {
    const portico_window_opts *cfg = w->presenter.opts;
    android_back_focus(w->focused);
    const int64_t now = portico_window_now_ns();
    const int64_t sim = w->pulse_ns ? w->pulse_ns : now;
    float dt = w->last_ns && sim > w->last_ns ? (float)(sim - w->last_ns) * 1e-9f : 0.0f;
    if (dt > 0.25f)
        dt = 0.25f;
    (void)portico_window_wake_take_due(&w->wake_ns, now);
    const bool frame_only = output_frame_only(cfg);
    portico_window_input in;
    portico_window_ui_frame report = {};
    bool more_input = false;
    if (!frame_only) {
        w->last_ns = sim;
        portico_window_input_drain(&w->input, &in, w->size, dt);
        /* IME edits can synthesize keys. Only direct input opens clipboard access. */
        const bool gesture = android_input_gesture(&in);
        more_input = android_ime_drain(&w->input, &in);
        w->clipboard.allow = w->focused && w->resumed && w->drawable && !w->closing && gesture;
        portico_window__ui_frame(cfg->ui, &in, &report);
        if (w->closing) {
            w->clipboard.allow = w->clipboard.pending = false;
            return PORTICO_WINDOW_OK;
        }
        if (w->focused && cfg->ui)
            android_ime_update(&report.text, w->scale);
        more_input |= android_clipboard_deliver(&w->clipboard, cfg->ui);
    }
    const portico_window_pace_inputs inputs = {
        .now_ns = now,
        .pulse_time_ns = w->pulse_ns,
        .time_source = PORTICO_WINDOW_TIME_COMPOSITOR,
        .pulse_fired = w->pulse_ns != 0,
        .pulse_pending = w->pulse_pending,
        .have_pulse_source = w->clock != nullptr,
        .input_held = portico_window_input_held(&w->input),
        .host_animating = w->animate,
        .input_changed = w->input_changed,
        .frame_policy = portico_window_take_frame_policy(&w->frame_policy),
        .has_host_content = output_content(cfg),
        .ui_animating = report.animating,
        .chrome_damaged = report.damaged,
        .caret_ticking = report.caret_ticking,
        .surface_needs_paint = w->repaint || w->input_changed,
    };
    w->animate = w->input_changed = false;
    const portico_window_pace_decision d = portico_window_pacer_tick(&w->pacer, &inputs);
    if (d.action == PORTICO_WINDOW_PACE_PAINT) {
        if (frame_only) {
            w->last_ns = sim;
            portico_window_input_drain(&w->input, &in, w->size, dt);
        }
        const portico_window_result r = publish(w, report.clear_color, &in);
        if (r != PORTICO_WINDOW_OK)
            return r;
        w->repaint = false;
    } else if (d.paint_deferred) {
        w->repaint = true;
    }
    if (d.request_pulse || w->animate)
        request_pulse(w);
    if (d.action == PORTICO_WINDOW_PACE_QUIESCE)
        portico_window__ui_quiesce(cfg->ui);
    else
        *wait_ns = d.wait_timeout_ns;
    *wait_ns = portico_window_wake_clamp(w->wake_ns, now, *wait_ns);
    if (more_input) {
        w->input_changed = true;
        *wait_ns = 0;
    }
    return PORTICO_WINDOW_OK;
}

static int wait_ms(android_window *w) {
    if (!w->resumed || !w->drawable || w->closing)
        return -1;
    android_presenter *p = &w->presenter;
    portico_window_result r = atomic_load(&p->error);
    if (atomic_exchange(&p->presented, false))
        android_reset_wsi_budget(&w->recovery);
    if (atomic_exchange(&p->retry, false))
        w->repaint = true;
    if ((w->resize || w->check_extent) && r == PORTICO_WINDOW_OK) {
        /* Display rotation can change the native dimensions before WSI
         * publishes its transform. Coalesce notifications until the next
         * display tick, including out-of-date feedback from the worker. */
        if (p->attached && w->clock && !w->pulse_ns) {
            request_pulse(w);
            return -1;
        }
        const int32_t width = ANativeWindow_getWidth(w->app->window);
        const int32_t height = ANativeWindow_getHeight(w->app->window);
        if (width <= 0 || height <= 0)
            return -1;
        /* A raw frame host has no WSI error to signal a resize. Refresh its
         * dimensions without detaching the still-live native handle. */
        w->check_extent = false;
        if (w->resize || (uint32_t)width != p->native.width ||
            (uint32_t)height != p->native.height) {
            w->resize = true;
            r = configure(w, (uint32_t)width, (uint32_t)height);
            if (r == PORTICO_WINDOW_RETRY)
                return -1; /* Zero-size WSI target. Wait for a window event. */
        } else if (density(w) != w->scale) {
            update_geometry(w);
        }
    }
    int64_t wait = -1;
    if (r == PORTICO_WINDOW_OK && !w->closing)
        r = tick(w, &wait);
    if (r == PORTICO_WINDOW_OK) {
        const int64_t ms = portico_window_wake_ns_to_ms_ceil(wait);
        return ms > INT_MAX ? INT_MAX : (int)ms;
    }
    if (atomic_load(&p->error) == PORTICO_WINDOW_OK && r != PORTICO_WINDOW_RETRY)
        android_log_failure("draw", r);
    switch (android_recover(&w->recovery, r)) {
    case ANDROID_RESTART_DEVICE:
        android_accessibility_update(nullptr, 1);
        cancel_input(w);
        /* Device callbacks can own queued work. Retire this generation
         * before reopening the queue for the replacement device. */
        portico_window_platform_wakeup_close();
        if (shutdown_device(w) == PORTICO_WINDOW_FAILED) {
            w->failed = true;
            portico_window_close();
            return -1;
        }
        portico_window_platform_wakeup_set_kick(kick, w->app->looper);
        w->last_ns = 0;
        w->resize = true;
        break;
    case ANDROID_REPLACE_SURFACE:
        detach(w);
        w->resize = true;
        break;
    case ANDROID_REBUILD_SWAPCHAIN:
        atomic_store(&p->error, PORTICO_WINDOW_OK);
        w->resize = true;
        break;
    case ANDROID_RETRY_FRAME:
        break;
    case ANDROID_FAIL:
        w->failed = true;
        portico_window_close();
        return -1;
    }
    w->repaint = true;
    return (int)portico_window_wake_ns_to_ms_ceil(portico_window_pacer_refresh_ns(&w->pacer));
}

/* The event seam and wakeup FIFO belong to one process-wide host. If a
 * second Activity races teardown, finish it without stealing the first
 * host's callbacks or leaving its framework thread waiting for glue. */
static int reject_activity(struct android_app *app) {
    ANativeActivity_finish(app->activity);
    while (!app->destroyRequested) {
        void *data = nullptr;
        const int id = ALooper_pollOnce(-1, nullptr, nullptr, &data);
        if (id == LOOPER_ID_MAIN || id == LOOPER_ID_INPUT) {
            struct android_poll_source *source = data;
            source->process(app, source);
        }
    }
    return 1;
}

static void android_on_a11y_prefs(const portico_window_a11y_prefs *prefs, void *user) {
    android_window *w = user;
    if (!w || !prefs)
        return;
    if (w->ui_started)
        portico_window__ui_set_a11y_prefs(w->presenter.opts->ui, prefs);
    w->repaint = true;
}

int portico_window_run_android(const portico_window_opts *cfg, bool admitted) {
    struct android_app *app = bound.app;
    if (!app || active || app->looper != ALooper_forThread())
        return 1;
    android_window w = {
        .app = app,
        .binding = bound,
        .recovery.device_restart_available = bound.recover_device,
        .presenter = {.opts = cfg, .looper = app->looper},
        .clock = AChoreographer_getInstance(),
    };
    bound = (portico_window_android_opts){};
    if (!admitted)
        return reject_activity(app);
    portico_window__event_seam_configure(cfg->on_event, cfg->user);
    active = &w;
    portico_window_pacer_init(&w.pacer);
    app->onAppCmd = command;
    app->onInputEvent = input;
    portico_window_platform_wakeup_set_kick(kick, app->looper);
    android_a11y_prefs_sync(app->activity, false);
    (void)portico_window_a11y_prefs__watch_backend(android_on_a11y_prefs, &w);
    android_back_init(app->activity, &w.input);
    if (cfg->ui) {
        android_ime_init(app->activity);
        android_accessibility_init(app->activity);
    }
    while (!app->destroyRequested) {
        int delay = wait_ms(&w);
        w.pulse_ns = 0;
        /* Coalesce rotation's configuration, resize and redraw notices
         * before negotiating another swapchain. Bound event work per tick. */
        for (int i = 0; i < 32 && !app->destroyRequested; ++i) {
            void *data = nullptr;
            const int id = ALooper_pollOnce(delay, nullptr, nullptr, &data);
            if (id == ALOOPER_POLL_ERROR) {
                w.failed = true;
                portico_window_close();
                break;
            }
            if (id != LOOPER_ID_MAIN && id != LOOPER_ID_INPUT)
                break;
            struct android_poll_source *source = data;
            source->process(app, source);
            delay = 0;
        }
        if (!app->destroyRequested)
            portico_window_platform_wakeup_drain();
    }

    portico_window_platform_wakeup_close();
    portico_window_a11y_prefs__unwatch_backend();
    android_a11y_prefs_reset();
    android_back_shutdown();
    if (cfg->ui) {
        android_ime_shutdown();
        portico_window_a11y_shutdown();
    }
    if (shutdown_device(&w) != PORTICO_WINDOW_OK)
        w.failed = true;
    app->onAppCmd = nullptr;
    app->onInputEvent = nullptr;
    (void)portico_window_android_set_keep_screen_on(false);
    (void)portico_window_android_set_immersive(false);
    active = nullptr;
    portico_window__event_seam_clear();
    return w.failed ? 1 : 0;
}
