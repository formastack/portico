#include <portico/render.h>
/* app.c — ui bound to the window UI-host seam (window/host.h).
 *
 * Everything here is portable: no platform header, no backend #ifdef. The
 * window backends reach ui only through the function table built in
 * portico_app_run. */

#include "../../version.h"
#include "host_binding.h"

#include <portico/ui/devtools.h>
#include <portico/window/dnd.h>
#include <stdlib.h>
#include <string.h>

PORTICO_DEFINE_VERSION(portico_app, PORTICO_APP)

/* ------------------------------------------------------------------ */
/*  Vocabulary agreement                                               */
/* ------------------------------------------------------------------ */
/* window and ui name the same things with their own constants so neither
 * includes the other. The conversions below are value copies; these
 * assertions are what make that sound. A change on either side fails here,
 * at compile time, in the one translation unit that sees both. */

#define AP_SAME(a, b) static_assert((int)(a) == (int)(b), #a " must equal " #b)

AP_SAME(PORTICO_WINDOW_DND_ACTION_NONE, PORTICO_UI_DND_ACTION_NONE);
AP_SAME(PORTICO_WINDOW_DND_ACTION_COPY, PORTICO_UI_DND_ACTION_COPY);
AP_SAME(PORTICO_WINDOW_DND_ACTION_MOVE, PORTICO_UI_DND_ACTION_MOVE);
AP_SAME(PORTICO_WINDOW_DND_ACTION_LINK, PORTICO_UI_DND_ACTION_LINK);
AP_SAME(PORTICO_WINDOW_DND_ACTION_ASK, PORTICO_UI_DND_ACTION_ASK);

AP_SAME(PORTICO_WINDOW_BUTTON_LEFT, PORTICO_UI_MOUSE_LEFT);
AP_SAME(PORTICO_WINDOW_BUTTON_RIGHT, PORTICO_UI_MOUSE_RIGHT);
AP_SAME(PORTICO_WINDOW_BUTTON_MIDDLE, PORTICO_UI_MOUSE_MIDDLE);
AP_SAME(PORTICO_WINDOW_BUTTON_BACK, PORTICO_UI_MOUSE_BACK);
AP_SAME(PORTICO_WINDOW_BUTTON_FORWARD, PORTICO_UI_MOUSE_FORWARD);
AP_SAME(PORTICO_WINDOW_BUTTON_COUNT, PORTICO_UI_MOUSE_COUNT);

AP_SAME(PORTICO_WINDOW_POINTER_MOUSE, PORTICO_UI_POINTER_MOUSE);
AP_SAME(PORTICO_WINDOW_POINTER_TOUCH, PORTICO_UI_POINTER_TOUCH);
AP_SAME(PORTICO_WINDOW_POINTER_PEN, PORTICO_UI_POINTER_PEN);

AP_SAME(PORTICO_WINDOW_KEY_ESCAPE, PORTICO_UI_KEY_ESCAPE);
AP_SAME(PORTICO_WINDOW_KEY_TAB, PORTICO_UI_KEY_TAB);
AP_SAME(PORTICO_WINDOW_KEY_RETURN, PORTICO_UI_KEY_RETURN);
AP_SAME(PORTICO_WINDOW_KEY_BACKSPACE, PORTICO_UI_KEY_BACKSPACE);
AP_SAME(PORTICO_WINDOW_KEY_DELETE, PORTICO_UI_KEY_DELETE);
AP_SAME(PORTICO_WINDOW_KEY_LEFT, PORTICO_UI_KEY_LEFT);
AP_SAME(PORTICO_WINDOW_KEY_RIGHT, PORTICO_UI_KEY_RIGHT);
AP_SAME(PORTICO_WINDOW_KEY_HOME, PORTICO_UI_KEY_HOME);
AP_SAME(PORTICO_WINDOW_KEY_END, PORTICO_UI_KEY_END);
AP_SAME(PORTICO_WINDOW_KEY_UP, PORTICO_UI_KEY_UP);
AP_SAME(PORTICO_WINDOW_KEY_DOWN, PORTICO_UI_KEY_DOWN);
AP_SAME(PORTICO_WINDOW_KEY_F1, PORTICO_UI_KEY_F1);
AP_SAME(PORTICO_WINDOW_KEY_F12, PORTICO_UI_KEY_F12);

AP_SAME(PORTICO_WINDOW_MOD_SHIFT, PORTICO_UI_MOD_SHIFT);
AP_SAME(PORTICO_WINDOW_MOD_CTRL, PORTICO_UI_MOD_CTRL);
AP_SAME(PORTICO_WINDOW_MOD_ALT, PORTICO_UI_MOD_ALT);
AP_SAME(PORTICO_WINDOW_MOD_SUPER, PORTICO_UI_MOD_SUPER);

AP_SAME(PORTICO_WINDOW_INPUT_MAX_KEYS, PORTICO_UI_INPUT_MAX_KEYS);
AP_SAME(PORTICO_WINDOW_PREEDIT_MAX, PORTICO_UI_PREEDIT_MAX);
AP_SAME(PORTICO_RENDER_DAMAGE_RECTS_CAPACITY, PORTICO_UI_DAMAGE_RECTS_CAPACITY);
static_assert(sizeof((portico_window_input *)nullptr)->text_utf8 ==
                  sizeof((portico_ui_input *)nullptr)->text_utf8,
              "committed-text buffers must match");
static_assert(sizeof((portico_window_input *)nullptr)->preedit_utf8 ==
                  sizeof((portico_ui_input *)nullptr)->preedit_utf8,
              "preedit buffers must match");

AP_SAME(PORTICO_WINDOW_ROLE_NONE, PORTICO_UI_ROLE_NONE);
AP_SAME(PORTICO_WINDOW_ROLE_GROUP, PORTICO_UI_ROLE_GROUP);
AP_SAME(PORTICO_WINDOW_ROLE_LABEL, PORTICO_UI_ROLE_LABEL);
AP_SAME(PORTICO_WINDOW_ROLE_BUTTON, PORTICO_UI_ROLE_BUTTON);
AP_SAME(PORTICO_WINDOW_ROLE_CHECKBOX, PORTICO_UI_ROLE_CHECKBOX);
AP_SAME(PORTICO_WINDOW_ROLE_SLIDER, PORTICO_UI_ROLE_SLIDER);
AP_SAME(PORTICO_WINDOW_ROLE_DISCLOSURE, PORTICO_UI_ROLE_DISCLOSURE);
AP_SAME(PORTICO_WINDOW_ROLE_SCROLLAREA, PORTICO_UI_ROLE_SCROLLAREA);
AP_SAME(PORTICO_WINDOW_ROLE_TEXTFIELD, PORTICO_UI_ROLE_TEXTFIELD);
AP_SAME(PORTICO_WINDOW_ROLE_TEXTAREA, PORTICO_UI_ROLE_TEXTAREA);
AP_SAME(PORTICO_WINDOW_ROLE_MENU, PORTICO_UI_ROLE_MENU);
AP_SAME(PORTICO_WINDOW_ROLE_RADIO, PORTICO_UI_ROLE_RADIO);
AP_SAME(PORTICO_WINDOW_ROLE_DIALOG, PORTICO_UI_ROLE_DIALOG);
AP_SAME(PORTICO_WINDOW_ROLE_PROGRESS, PORTICO_UI_ROLE_PROGRESS);
AP_SAME(PORTICO_WINDOW_ROLE_TABLE, PORTICO_UI_ROLE_TABLE);
AP_SAME(PORTICO_WINDOW_ROLE_ROW, PORTICO_UI_ROLE_ROW);
AP_SAME(PORTICO_WINDOW_ROLE_MENUITEM, PORTICO_UI_ROLE_MENUITEM);
AP_SAME(PORTICO_WINDOW_ROLE_LINK, PORTICO_UI_ROLE_LINK);
AP_SAME(PORTICO_WINDOW_ROLE_COLUMN_HEADER, PORTICO_UI_ROLE_COLUMN_HEADER);
AP_SAME(PORTICO_WINDOW_ROLE_TREE, PORTICO_UI_ROLE_TREE);
AP_SAME(PORTICO_WINDOW_ROLE_TREEITEM, PORTICO_UI_ROLE_TREEITEM);

AP_SAME(PORTICO_WINDOW_A11Y_FOCUSED, PORTICO_UI_A11Y_FOCUSED);
AP_SAME(PORTICO_WINDOW_A11Y_DISABLED, PORTICO_UI_A11Y_DISABLED);
AP_SAME(PORTICO_WINDOW_A11Y_CHECKED, PORTICO_UI_A11Y_CHECKED);
AP_SAME(PORTICO_WINDOW_A11Y_EXPANDED, PORTICO_UI_A11Y_EXPANDED);
AP_SAME(PORTICO_WINDOW_A11Y_READONLY, PORTICO_UI_A11Y_READONLY);
AP_SAME(PORTICO_WINDOW_A11Y_SELECTED, PORTICO_UI_A11Y_SELECTED);
static_assert(sizeof(portico_window_node_id) == sizeof(portico_ui_id),
              "node ids must have one width");

/* ------------------------------------------------------------------ */
/*  State                                                              */
/* ------------------------------------------------------------------ */

/* ap_app is declared in host_binding.h. */

static _Thread_local ap_app *g_active_app = nullptr;

#if PORTICO_DEVTOOLS_ENABLED
/* The toggle follows ui's key convention (ADR-0202), so it uses the same
 * shortcut modifier as text editing: Cmd+Option+I under MAC, Ctrl+Shift+I
 * under PC (ADR-0195). */
static bool ap_devtools_consume_shortcut(const portico_ui *ui, portico_ui_input *li) {
    const bool mac = portico_ui_get_key_convention(ui) == PORTICO_UI_KEYS_MAC;
    const uint32_t want = mac ? PORTICO_UI_MOD_SUPER | PORTICO_UI_MOD_ALT
                              : PORTICO_UI_MOD_CTRL | PORTICO_UI_MOD_SHIFT;
    const uint32_t forbid = mac ? PORTICO_UI_MOD_CTRL | PORTICO_UI_MOD_SHIFT
                                : PORTICO_UI_MOD_ALT | PORTICO_UI_MOD_SUPER;
    if ((li->mods & want) != want || (li->mods & forbid) != 0)
        return false;
    for (uint32_t i = 0; i < li->key_count; ++i) {
        const portico_ui_key_event *ev = &li->keys[i];
        if (ev->pressed && !ev->repeat && (ev->key == 'i' || ev->key == 'I')) {
            /* Strip the toggle key so opts->build never sees it. */
            for (uint32_t j = i + 1; j < li->key_count; ++j)
                li->keys[j - 1] = li->keys[j];
            li->key_count--;
            return true;
        }
    }
    return false;
}
#endif

/* ------------------------------------------------------------------ */
/*  Theme policy                                                       */
/* ------------------------------------------------------------------ */

/* Raised-contrast variant of the current token set: white on black, full
 * strength borders. Applied as a mutation of the scheme preset so the result
 * is deliberate, not a second preset to keep in sync. */
static void ap_apply_theme(ap_app *app) {
    portico_ui_theme th = app->dark ? portico_ui_theme_dark() : portico_ui_theme_default();
    if (app->high_contrast) {
        th.color_bg = optics_gfx_color_rgba(0x00, 0x00, 0x00, 0xff);
        th.color_fg = optics_gfx_color_rgba(0xff, 0xff, 0xff, 0xff);
        th.color_hover = optics_gfx_color_rgba(0x2a, 0x2a, 0x2a, 0xff);
        th.color_active = optics_gfx_color_rgba(0x55, 0x55, 0x55, 0xff);
        th.color_border = th.color_fg;
        th.color_disabled = optics_gfx_color_rgba(0xaa, 0xaa, 0xaa, 0xff);
    }
    portico_ui_set_theme(app->ui, th);
}

/* ------------------------------------------------------------------ */
/*  ui → window services                                             */
/* ------------------------------------------------------------------ */

static void ap_clip_request_text(void *user) {
    ap_app *app = user;
    if (app->services.clipboard_request_text)
        app->services.clipboard_request_text(app->services.user);
}

static void ap_clip_set_text(const char *utf8, size_t len, void *user) {
    ap_app *app = user;
    if (app->services.clipboard_set_text)
        app->services.clipboard_set_text(utf8, len, app->services.user);
}

static int ap_start_drag(const char *text, size_t len, uint32_t actions, void *user) {
    ap_app *app = user;
    return app->services.start_drag
               ? app->services.start_drag(text, len, actions, app->services.user)
               : -1;
}

/* ------------------------------------------------------------------ */
/*  portico_render_host implementation                                        */
/* ------------------------------------------------------------------ */

static void ap_destroy(void *user) {
    ap_app *app = user;
    if (app->ui)
        portico_ui_release(app->ui);
    app->ui = nullptr;
}

static bool ap_start(void *user, const portico_render_start_info *info) {
    ap_app *app = user;
    app->device = info->device;
    app->services = info->services;
    app->dark = info->dark;

    const portico_ui_theme theme =
        info->dark ? portico_ui_theme_dark() : portico_ui_theme_default();
    const portico_ui_desc desc = {
        .device = info->device,
        .theme = &theme,
        .scale = info->scale,
        .clipboard = {.request_text = ap_clip_request_text,
                      .set_text = ap_clip_set_text,
                      .user = app},
        .dnd = {.start_drag = ap_start_drag, .user = app},
        .key_convention = app->opts->key_convention,
    };
    if (portico_ui_create(&desc, &app->ui) != OPTICS_GFX_OK)
        return false;

    if (app->opts->start && !app->opts->start(app->ui, app->device, app->opts->user)) {
        /* Native hosts only tear down a UI whose start completed. */
        if (app->device)
            (void)optics_gfx_device_wait_idle(app->device);
        ap_destroy(app);
        return false;
    }
    app->app_started = true;
    return true;
}

static void ap_stop(void *user) {
    ap_app *app = user;
    if (app->app_started && app->opts->stop)
        app->opts->stop(app->ui, app->device, app->opts->user);
    app->app_started = false;
}

static portico_window_cursor ap_cursor(portico_ui_cursor_hint hint) {
    switch (hint) {
    case PORTICO_UI_CURSOR_POINTER:
        return PORTICO_WINDOW_CURSOR_POINTER;
    case PORTICO_UI_CURSOR_TEXT:
        return PORTICO_WINDOW_CURSOR_TEXT;
    case PORTICO_UI_CURSOR_RESIZE_EW:
        return PORTICO_WINDOW_CURSOR_RESIZE_EW;
    case PORTICO_UI_CURSOR_RESIZE_NS:
        return PORTICO_WINDOW_CURSOR_RESIZE_NS;
    case PORTICO_UI_CURSOR_GRAB:
        return PORTICO_WINDOW_CURSOR_GRAB;
    case PORTICO_UI_CURSOR_GRABBING:
        return PORTICO_WINDOW_CURSOR_GRABBING;
    case PORTICO_UI_CURSOR_BUSY:
        return PORTICO_WINDOW_CURSOR_BUSY;
    case PORTICO_UI_CURSOR_CROSSHAIR:
        return PORTICO_WINDOW_CURSOR_CROSSHAIR;
    case PORTICO_UI_CURSOR_NOT_ALLOWED:
        return PORTICO_WINDOW_CURSOR_NOT_ALLOWED;
    case PORTICO_UI_CURSOR_RESIZE_NWSE:
        return PORTICO_WINDOW_CURSOR_RESIZE_NWSE;
    case PORTICO_UI_CURSOR_RESIZE_NESW:
        return PORTICO_WINDOW_CURSOR_RESIZE_NESW;
    case PORTICO_UI_CURSOR_MOVE:
        return PORTICO_WINDOW_CURSOR_MOVE;
    case PORTICO_UI_CURSOR_COPY:
        return PORTICO_WINDOW_CURSOR_COPY;
    case PORTICO_UI_CURSOR_ZOOM_IN:
        return PORTICO_WINDOW_CURSOR_ZOOM_IN;
    case PORTICO_UI_CURSOR_ZOOM_OUT:
        return PORTICO_WINDOW_CURSOR_ZOOM_OUT;
    case PORTICO_UI_CURSOR_HIDDEN:
        return PORTICO_WINDOW_CURSOR_HIDDEN;
    case PORTICO_UI_CURSOR_DEFAULT:
    default:
        return PORTICO_WINDOW_CURSOR_DEFAULT;
    }
}

static void ap_fold_input(const portico_window_input *in, portico_ui_input *out) {
    *out = (portico_ui_input){};
    out->cursor = (optics_gfx_point){in->cursor.x, in->cursor.y};
    out->pointer_kind = (portico_ui_pointer_kind)in->pointer_kind;
    for (int i = 0; i < PORTICO_UI_MOUSE_COUNT; i++) {
        out->mouse_down[i] = in->mouse_down[i];
        out->mouse_pressed[i] = in->mouse_pressed[i];
        out->mouse_released[i] = in->mouse_released[i];
    }
    out->scroll_x = in->scroll_x;
    out->scroll_y = in->scroll_y;
    out->scroll_pixels_x = in->scroll_pixels_x;
    out->scroll_pixels_y = in->scroll_pixels_y;
    out->mods = in->mods;
    static_assert(sizeof out->key_state.down == sizeof in->key_state.down, "key masks must match");
    memcpy(out->key_state.down, in->key_state.down, sizeof out->key_state.down);
    out->key_state.overflowed = in->key_state.overflowed;
    memcpy(out->text_utf8, in->text_utf8, sizeof out->text_utf8);
    out->key_count =
        in->key_count < PORTICO_UI_INPUT_MAX_KEYS ? in->key_count : PORTICO_UI_INPUT_MAX_KEYS;
    for (uint32_t i = 0; i < out->key_count; i++)
        out->keys[i] = (portico_ui_key_event){
            .key = in->keys[i].key, .pressed = in->keys[i].pressed, .repeat = in->keys[i].repeat};
    out->display_size = (optics_gfx_point){in->display_size.x, in->display_size.y};
    out->dt_seconds = in->dt_seconds;
    memcpy(out->preedit_utf8, in->preedit_utf8, sizeof out->preedit_utf8);
    out->preedit_cursor = in->preedit_cursor;
    out->preedit_sel_lo = in->preedit_sel_lo;
    out->preedit_sel_hi = in->preedit_sel_hi;
    out->ime_delete_before = in->ime_delete_before;
    out->ime_delete_after = in->ime_delete_after;
    out->ime_field_id = in->ime_field_id;
    out->ime_selection = in->ime_selection;
    out->ime_cursor = in->ime_cursor;
    out->ime_anchor = in->ime_anchor;
    out->pen_active = in->pen_active;
    out->pen_pressure = in->pen_pressure;
    out->pen_eraser = in->pen_eraser;
}

static portico_window_rect ap_rect(optics_gfx_rect r) {
    return (portico_window_rect){r.x, r.y, r.w, r.h};
}
static void ap_frame(void *user, const portico_window_input *in, portico_window_ui_frame *out) {
    ap_app *app = user;
    portico_ui_input li;
    ap_fold_input(in, &li);

#if PORTICO_DEVTOOLS_ENABLED
    if (app->devtools_active && ap_devtools_consume_shortcut(app->ui, &li)) {
        app->devtools.open = !app->devtools.open;
        if (!app->devtools.open)
            app->devtools.picking = false;
    }
    const int64_t build_start_ns = portico_window_now_ns();
#endif
    portico_ui_begin(app->ui, &li);
    if (app->opts->build)
        app->opts->build(app->ui, &li, app->opts->user);
#if PORTICO_DEVTOOLS_ENABLED
    if (app->devtools_active) {
        size_t bytes_resident = 0;
        /* Only sample GPU allocator stats while the Frame panel is visible
         * (optics_gfx_device_memory_stats settles in-flight upload fences). */
        if (app->devtools.open && app->devtools.panel == PORTICO_UI_DEVTOOLS_FRAME && app->device) {
            optics_gfx_memory_stats ms = {};
            optics_gfx_device_memory_stats(app->device, &ms);
            bytes_resident = (size_t)ms.bytes_in_use;
        }
        const portico_ui_devtools_metrics metrics = {
            .cpu_frame_ms = app->devtools_cpu_frame_ms,
            .bytes_resident = bytes_resident,
            .damage = app->devtools_damage_known ? app->devtools_damage : nullptr,
            .damage_count = app->devtools_damage_count,
        };
        (void)portico_ui_devtools(app->ui, &(portico_ui_devtools_opts){
                                               .id = "app_devtools",
                                               .state = &app->devtools,
                                               .metrics = &metrics,
                                           });
    }
#endif
    portico_ui_end(app->ui);
#if PORTICO_DEVTOOLS_ENABLED
    /* The panel shows the previous build: this one is still running while the
     * panel is built. */
    if (app->devtools_active)
        app->devtools_cpu_frame_ms = (float)(portico_window_now_ns() - build_start_ns) / 1.0e6f;
#endif

    /* Drain the live-region ring (ADR-0191): every announcement queued during
     * this build reaches the host once, in order. Draining happens even
     * without a sink so the ring never carries a stale message into the next
     * frame. */
    {
        char announce_text[PORTICO_UI_ANNOUNCEMENT_TEXT_MAX];
        portico_ui_announcement_priority prio = PORTICO_UI_ANNOUNCEMENT_POLITE;
        while (portico_ui_take_announcement(
            app->ui, &(portico_ui_take_announcement_opts){.out = announce_text,
                                                          .capacity = sizeof announce_text,
                                                          .out_priority = &prio})) {
#if PORTICO_DEVTOOLS_ENABLED
            if (app->devtools_active)
                portico_ui_devtools_record_announcement(&app->devtools, announce_text, prio);
#endif
            if (app->opts->announce)
                app->opts->announce(announce_text, prio, app->opts->user);
        }
    }

    /* Drain the semantic interaction feedback ring (ADR-0213): every event
     * emitted during this frame (including post-build Tab focus moves) reaches
     * the host once in FIFO order. Always drain even when no sink is installed
     * so stale events never carry into a later frame. */
    {
        portico_ui_feedback_event ev = {};
        while (portico_ui_take_feedback(app->ui, &ev)) {
            if (app->opts->feedback)
                app->opts->feedback(&ev, app->opts->user);
        }
    }

    const portico_ui_text_context text = portico_ui_text_context_get(app->ui);
    *out = (portico_window_ui_frame){
        .damaged = portico_ui_frame_needs_repaint(app->ui),
        .animating = portico_ui_anim_pending(app->ui),
        /* ui is the single authority for the blink phase (ADR-0151). */
        .caret_ticking = portico_ui_caret_clock_live(app->ui),
        .cursor = ap_cursor(portico_ui_get_cursor_hint(app->ui)),
        .text = {.utf8 = text.utf8,
                 .len = text.len,
                 .cursor = text.cursor,
                 .field_id = text.field_id,
                 .password = text.password,
                 .selection_anchor = text.selection_anchor,
                 .multiline = text.multiline,
                 .caret = ap_rect(portico_ui_caret_rect(app->ui))},
        .clear_color = portico_ui_get_theme(app->ui).color_bg,
    };
}

static void ap_set_scale(void *user, float scale) {
    ap_app *app = user;
    portico_ui_set_scale(app->ui, scale);
}

static void ap_set_color_scheme(void *user, portico_window_color_scheme scheme) {
    ap_app *app = user;
    /* Configuration updates such as rotation can repeat the current scheme.
     * Preserve application tokens until the effective preference changes. */
    const bool dark = scheme != PORTICO_WINDOW_COLOR_SCHEME_PREFER_LIGHT;
    if (app->opts->dark || app->dark == dark)
        return;
    app->dark = dark;
    ap_apply_theme(app);
}

static void ap_set_a11y_prefs(void *user, const portico_window_a11y_prefs *prefs) {
    ap_app *app = user;
    portico_ui_set_reduced_motion(app->ui, prefs->reduced_motion);
    portico_ui_set_text_scale(app->ui, prefs->text_scale);
    /* Touch the theme only on a contrast transition, so an application's own
     * token customisations survive an unrelated preference change. */
    if (prefs->high_contrast != app->high_contrast) {
        app->high_contrast = prefs->high_contrast;
        ap_apply_theme(app);
    }
}

static void ap_paste(void *user, const char *utf8, size_t len) {
    ap_app *app = user;
    portico_ui_paste(app->ui, &(portico_ui_paste_opts){.utf8 = utf8, .len = len});
}

static void ap_drop(void *user, const char *utf8, size_t len, portico_window_point pos) {
    ap_app *app = user;
    portico_ui_deliver_drop(app->ui, &(portico_ui_deliver_drop_opts){
                                         .payload = utf8, .len = len, .pos = {pos.x, pos.y}});
}

static void ap_quiesce(void *user) {
    ap_app *app = user;
    /* The text engine's high-water scratch from a one-off huge paste can go
     * home while nothing is on screen to shape (ADR-0072). */
    portico_ui_text_compact(app->ui);
}

static uint32_t ap_damage_rects(void *user, optics_gfx_rect *rects, uint32_t capacity) {
    ap_app *app = user;
    const uint32_t n = portico_ui_damage_rects(
        app->ui, &(portico_ui_damage_opts){.rects = rects, .capacity = capacity});
#if PORTICO_DEVTOOLS_ENABLED
    /* DevTools presents the damage the host named for this frame (ADR-0195);
     * copy it now because the list is only valid until the next begin. */
    if (rects && app->devtools_active) {
        uint32_t keep = n < PORTICO_UI_DAMAGE_RECTS_CAPACITY ? n : PORTICO_UI_DAMAGE_RECTS_CAPACITY;
        if (keep > capacity)
            keep = capacity;
        memcpy(app->devtools_damage, rects, (size_t)keep * sizeof(rects[0]));
        app->devtools_damage_count = keep;
        app->devtools_damage_known = true;
    }
#endif
    return n;
}

/* portico_render_snapshot is portico_ui_scene_snapshot seen from below the seam. */
static optics_gfx_result ap_snapshot_create(void *user, portico_render_snapshot **out) {
    ap_app *app = user;
    portico_ui_scene_snapshot *snapshot = nullptr;
    const optics_gfx_result r = portico_ui_snapshot_create(app->ui, &snapshot);
    *out = (portico_render_snapshot *)snapshot;
    return r;
}

static optics_gfx_result ap_snapshot_submit(const portico_render_snapshot *snapshot,
                                            optics_gfx_canvas *canvas) {
    return portico_ui_snapshot_submit((const portico_ui_scene_snapshot *)snapshot, canvas);
}

static optics_gfx_result ap_snapshot_activate(void *user, portico_render_snapshot *snapshot) {
    ap_app *app = user;
    return portico_ui_snapshot_activate(app->ui, (portico_ui_scene_snapshot *)snapshot);
}

static portico_render_snapshot *ap_snapshot_retain(portico_render_snapshot *snapshot) {
    return (portico_render_snapshot *)portico_ui_snapshot_retain(
        (portico_ui_scene_snapshot *)snapshot);
}

static void ap_snapshot_release(portico_render_snapshot *snapshot) {
    portico_ui_snapshot_release((portico_ui_scene_snapshot *)snapshot);
}

typedef struct ap_walk {
    portico_window_a11y_visit_fn visit;
    void *user;
} ap_walk;

static void ap_a11y_visit(const portico_ui_semantics *s, optics_gfx_rect bounds, portico_ui_id id,
                          portico_ui_id parent, void *user) {
    const ap_walk *walk = user;
    const portico_window_semantics sem = {.role = (portico_window_role)s->role,
                                          .name = s->name,
                                          .value = s->value,
                                          .description = s->description,
                                          .flags = s->flags};
    walk->visit(&sem, ap_rect(bounds), id, parent, walk->user);
}

static void ap_a11y_walk(void *user, portico_window_a11y_visit_fn visit, void *visit_user) {
    ap_app *app = user;
    ap_walk walk = {.visit = visit, .user = visit_user};
    portico_ui_accessibility_walk(app->ui, ap_a11y_visit, &walk);
}

static void ap_a11y_activate(void *user, portico_window_node_id id) {
    ap_app *app = user;
    portico_ui_a11y_activate(app->ui, id);
}

/* Focus without activation: what a client means by "move to this element". */
static void ap_a11y_focus(void *user, portico_window_node_id id) {
    ap_app *app = user;
    portico_ui_set_focus(app->ui, id);
}

/* ------------------------------------------------------------------ */
/*  Entry point                                                        */
/* ------------------------------------------------------------------ */

portico_render_host portico_app__bind(ap_app *app, const portico_app_opts *opts) {
    *app = (ap_app){.opts = opts};
#if PORTICO_DEVTOOLS_ENABLED
    if (opts) {
        switch (opts->devtools) {
        case PORTICO_APP_DEVTOOLS_ON:
            app->devtools_active = true;
            break;
        case PORTICO_APP_DEVTOOLS_ENV: {
            const char *env = getenv("PORTICO_DEVTOOLS");
            if (env && (strcmp(env, "1") == 0 || strcmp(env, "true") == 0)) {
                app->devtools_active = true;
            } else if (env && strcmp(env, "open") == 0) {
                app->devtools_active = true;
                app->devtools.open = true;
            }
            break;
        }
        case PORTICO_APP_DEVTOOLS_OFF:
        default:
            break;
        }
        if (app->devtools_active)
            app->devtools.overlays = PORTICO_UI_DEVTOOLS_OVERLAY_SELECTION;
    }
#endif
    return (portico_render_host){
        .window =
            {
                .user = app,
                .frame = ap_frame,
                .set_scale = ap_set_scale,
                .set_color_scheme = ap_set_color_scheme,
                .set_a11y_prefs = ap_set_a11y_prefs,
                .paste = ap_paste,
                .drop = ap_drop,
                .quiesce = ap_quiesce,
                .a11y_walk = ap_a11y_walk,
                .a11y_activate = ap_a11y_activate,
                .a11y_focus = ap_a11y_focus,
            },
        .start = ap_start,
        .stop = ap_stop,
        .destroy = ap_destroy,
        .damage_rects = ap_damage_rects,
        .snapshot_create = ap_snapshot_create,
        .snapshot_submit = ap_snapshot_submit,
        .snapshot_activate = ap_snapshot_activate,
        .snapshot_retain = ap_snapshot_retain,
        .snapshot_release = ap_snapshot_release,
    };
}

PORTICO_APP_API int portico_app_run(const portico_app_opts *opts) {
    if (!opts)
        return 1;

    ap_app app;
    const portico_render_host host = portico_app__bind(&app, opts);
    ap_app *previous = g_active_app;
    g_active_app = &app;
    const int rc = portico_render_run(&(portico_render_opts){
        .title = opts->title,
        .app_id = opts->app_id,
        .width = opts->width,
        .height = opts->height,
        .dark = opts->dark,
        .ui = &host,
        .log_raw = opts->log_raw,
        .no_clear = opts->no_clear,
        .client_side_decorations = opts->client_side_decorations,
        .on_event = opts->on_event,
        .record = opts->record,
        .prepare = opts->prepare,
        .user = opts->user,
    });
    g_active_app = previous;
    return rc;
}

PORTICO_APP_API void portico_app_quit(void) {
    portico_window_close();
}

PORTICO_APP_API void portico_app_request_frame(void) {
    portico_window_request_animation_frame();
}

PORTICO_APP_API int portico_app_post(portico_app_main_fn fn, void *user) {
    return portico_window_post_to_main_thread(fn, user);
}

PORTICO_APP_API bool portico_app_get_geometry(int32_t *out_width, int32_t *out_height) {
    return portico_window_get_geometry(out_width, out_height);
}

PORTICO_APP_API bool portico_app_prefers_dark(void) {
    if (g_active_app)
        return g_active_app->dark;
    return portico_window_system_prefers_dark();
}

PORTICO_APP_API void portico_app_toggle_devtools(void) {
#if PORTICO_DEVTOOLS_ENABLED
    if (g_active_app && g_active_app->devtools_active) {
        g_active_app->devtools.open = !g_active_app->devtools.open;
        if (!g_active_app->devtools.open)
            g_active_app->devtools.picking = false;
        portico_window_request_animation_frame();
    }
#endif
}

/* ------------------------------------------------------------------ */
/*  Headless application session                                       */
/* ------------------------------------------------------------------ */

struct portico_app_headless {
    portico_app_opts opts;
    ap_app app;
    portico_render_host host;
    portico_render_headless *window;
};

static portico_window_event_disposition ap_headless_on_event(portico_window_event *ev, void *user) {
    portico_app_headless *s = user;
    if (!s || !s->opts.on_event)
        return PORTICO_WINDOW_EVENT_PASS;
    ap_app *prev = g_active_app;
    g_active_app = &s->app;
    portico_window_event_disposition disp = s->opts.on_event(ev, s->opts.user);
    g_active_app = prev;
    return disp;
}

static void ap_headless_record(optics_gfx_encoder *enc, float scale, void *user) {
    portico_app_headless *s = user;
    if (!s || !s->opts.record)
        return;
    ap_app *prev = g_active_app;
    g_active_app = &s->app;
    s->opts.record(enc, scale, s->opts.user);
    g_active_app = prev;
}

static void ap_headless_prepare(optics_gfx_frame *frame, optics_gfx_canvas *canvas,
                                optics_gfx_device *device, float scale, void *user) {
    portico_app_headless *s = user;
    if (!s || !s->opts.prepare)
        return;
    ap_app *prev = g_active_app;
    g_active_app = &s->app;
    s->opts.prepare(frame, canvas, device, scale, s->opts.user);
    g_active_app = prev;
}

PORTICO_APP_API optics_gfx_result portico_app_headless_create(const portico_app_headless_opts *opts,
                                                              portico_app_headless **out) {
    if (!opts || !out)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;
    *out = nullptr;

    portico_app_headless *s = calloc(1u, sizeof *s);
    if (!s)
        return OPTICS_GFX_ERROR_OUT_OF_MEMORY;

    s->opts = opts->app;
    s->host = portico_app__bind(&s->app, &s->opts);

    portico_render_headless_desc wdesc = {
        .width = s->opts.width,
        .height = s->opts.height,
        .scale = opts->scale,
        .dark = s->opts.dark,
        .gpu = opts->gpu,
        .no_clear = s->opts.no_clear,
        .ui = &s->host,
        .on_event = s->opts.on_event ? ap_headless_on_event : nullptr,
        .record = s->opts.record ? ap_headless_record : nullptr,
        .prepare = s->opts.prepare ? ap_headless_prepare : nullptr,
        .user = s,
    };

    ap_app *prev = g_active_app;
    g_active_app = &s->app;
    optics_gfx_result res = portico_render_headless_create(&wdesc, &s->window);
    g_active_app = prev;
    if (res != OPTICS_GFX_OK) {
        free(s);
        return res;
    }

    *out = s;
    return OPTICS_GFX_OK;
}

PORTICO_APP_API void portico_app_headless_destroy(portico_app_headless *s) {
    if (!s)
        return;
    ap_app *prev = g_active_app;
    g_active_app = &s->app;
    portico_render_headless_destroy(s->window);
    g_active_app = prev;
    free(s);
}

PORTICO_APP_API optics_gfx_result portico_app_headless_step(portico_app_headless *s,
                                                            float dt_seconds) {
    if (!s || !s->window)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;
    ap_app *prev = g_active_app;
    g_active_app = &s->app;
    optics_gfx_result res = portico_render_headless_step(s->window, dt_seconds);
    g_active_app = prev;
    return res;
}

PORTICO_APP_API portico_render_headless *portico_app_headless_window(portico_app_headless *s) {
    return s ? s->window : nullptr;
}
