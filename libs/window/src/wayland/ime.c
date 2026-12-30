/* Wayland text-input-v3 session, compositor batches and per-frame caret updates. */
#include "wayland/internal.h"

/* Clamp a text-input-v3 byte offset (-1 = none) into [0, len]. */
static uint32_t clamp_preedit_off(int32_t off, uint32_t len) {
    if (off < 0)
        return 0;
    return (uint32_t)off > len ? len : (uint32_t)off;
}

static void wp_emit_preedit(wp_platform *pl, const char *utf8, int32_t cursor_begin,
                            int32_t cursor_end) {
    /* ti_preedit already staged a bounded, terminated UTF-8 string. */
    uint32_t plen = (uint32_t)strlen(utf8);
    uint32_t lo = clamp_preedit_off(cursor_begin, plen);
    uint32_t hi = cursor_end >= 0 ? clamp_preedit_off(cursor_end, plen) : lo;
    if (hi < lo)
        hi = lo;
    portico_window_emit_preedit(&pl->acc, (portico_window_event_preedit){
                                              .utf8 = utf8,
                                              .cursor = lo,
                                              .sel_lo = lo,
                                              .sel_hi = hi,
                                          });
}

/* The wire serial counts commits over the lifetime of one text-input object. */
static void im_commit(wp_ime_state *ime) {
    zwp_text_input_v3_commit(ime->input);
    ++ime->serial;
}

static void im_clear_preedit(portico_window_accum *acc) {
    acc->preedit[0] = '\0';
    acc->preedit_cursor = acc->preedit_sel_lo = acc->preedit_sel_hi = 0;
}

static void im_deactivate(wp_platform *pl) {
    wp_ime_state *ime = &pl->ime;
    if (ime->active && ime->surface) {
        zwp_text_input_v3_disable(ime->input);
        im_commit(ime);
    }
    ime->active = false;
    ime->cursor_valid = false;
    ime->delete_before = ime->delete_after = 0;
    memset(&ime->pending, 0, sizeof ime->pending);
    im_clear_preedit(&pl->acc);
}

typedef struct {
    const char *bytes;
    uint32_t length, cursor, anchor;
} surrounding_text;

/* Center the remaining budget around the complete selection. Keep both cut
 * points inside the borrowed slice, even when the host supplies no final NUL. */
static surrounding_text im_surrounding(const portico_window_text_context *ctx) {
    const char *s = ctx->utf8;
    const uint32_t len = ctx->len;
    const uint32_t cursor = (uint32_t)portico_window_utf8_floor_boundary(s, len, ctx->cursor);
    const uint32_t anchor =
        (uint32_t)portico_window_utf8_floor_boundary(s, len, ctx->selection_anchor);
    const uint32_t lo = cursor < anchor ? cursor : anchor;
    const uint32_t hi = cursor > anchor ? cursor : anchor;
    if (hi - lo > WP_SURROUNDING_MAX)
        return (surrounding_text){}; /* A partial selection would misrepresent edits. */

    uint32_t start = 0, end = len;
    if (len > WP_SURROUNDING_MAX) {
        const uint32_t left = (WP_SURROUNDING_MAX - (hi - lo)) / 2;
        start = lo > left ? lo - left : 0;
        if (start > len - WP_SURROUNDING_MAX)
            start = len - WP_SURROUNDING_MAX;
        while (start < lo && ((unsigned char)s[start] & 0xc0) == 0x80)
            ++start;
        end = start + (uint32_t)portico_window_utf8_floor_boundary(s + start, len - start,
                                                                   WP_SURROUNDING_MAX);
    }
    return (surrounding_text){s + start, end - start, cursor - start, anchor - start};
}

static bool im_report_surrounding(wp_ime_state *ime, surrounding_text text) {
    if (!text.bytes)
        return false;
    if (ime->active && ime->length == text.length && ime->cursor == text.cursor &&
        ime->anchor == text.anchor && !memcmp(ime->surrounding, text.bytes, text.length))
        return false;
    memcpy(ime->surrounding, text.bytes, text.length);
    ime->surrounding[text.length] = '\0';
    ime->length = text.length;
    ime->cursor = text.cursor;
    ime->anchor = text.anchor;
    zwp_text_input_v3_set_surrounding_text(ime->input, ime->surrounding, (int32_t)text.cursor,
                                           (int32_t)text.anchor);
    return true;
}

/* ------------------------------------------------------------------ */
/*  zwp_text_input_v3 listener (IME)                                  */
/* ------------------------------------------------------------------ */

static void ti_enter(void *data, struct zwp_text_input_v3 *ti, struct wl_surface *surface) {
    wp_platform *pl = data;
    (void)ti;
    pl->ime.surface = surface;
}

static void ti_leave(void *data, struct zwp_text_input_v3 *ti, struct wl_surface *surface) {
    wp_platform *pl = data;
    (void)ti;
    (void)surface;
    pl->ime.surface = nullptr;
    im_deactivate(pl);
}

static void ti_preedit(void *data, struct zwp_text_input_v3 *ti, const char *text,
                       int32_t cursor_begin, int32_t cursor_end) {
    wp_platform *pl = data;
    (void)ti;
    /* boundary-aware copy: a raw byte cap could split a multi-byte sequence
     * at the buffer edge and hand ui invalid UTF-8. */
    portico_window_utf8_copy(pl->ime.pending.preedit, sizeof pl->ime.pending.preedit, text);
    pl->ime.pending.preedit_cursor_begin = cursor_begin;
    pl->ime.pending.preedit_cursor_end = cursor_end; /* active clause (ui underline) */
    pl->ime.pending.has_preedit = true;
}

static void ti_commit(void *data, struct zwp_text_input_v3 *ti, const char *text) {
    wp_platform *pl = data;
    (void)ti;
    portico_window_utf8_copy(pl->ime.pending.commit, sizeof pl->ime.pending.commit, text);
    pl->ime.pending.has_commit = true;
}

static void ti_delete_surrounding(void *data, struct zwp_text_input_v3 *ti, uint32_t before,
                                  uint32_t after) {
    wp_platform *pl = data;
    (void)ti;
    pl->ime.pending.delete_before = before;
    pl->ime.pending.delete_after = after;
    pl->ime.pending.has_delete = true;
}

static void ti_done(void *data, struct zwp_text_input_v3 *ti, uint32_t serial) {
    wp_platform *pl = data;
    (void)ti;
    wp_ime_state *ime = &pl->ime;
    /* A reply to an older commit in this editor is valid. Never deliver a
     * late batch from an editor that no longer owns the session. */
    if (!ime->active || serial - ime->enabled_serial > ime->serial - ime->enabled_serial) {
        memset(&ime->pending, 0, sizeof ime->pending);
        return;
    }
    if (ime->pending.has_delete) {
        portico_window_event ev = {.type = PORTICO_WINDOW_EVENT_IME_DELETE,
                                   .ime_delete = {.before = ime->pending.delete_before,
                                                  .after = ime->pending.delete_after}};
        if (portico_window__event_seam_emit(&ev)) {
            ime->delete_before = ev.ime_delete.before;
            ime->delete_after = ev.ime_delete.after;
            ime->edit_field = ime->field_id;
        }
    }
    if (ime->pending.has_commit && ime->pending.commit[0]) {
        portico_window_emit_text(&pl->acc, ime->pending.commit, strlen(ime->pending.commit));
        ime->edit_field = ime->field_id;
    }
    if (ime->pending.has_preedit || pl->acc.preedit[0])
        wp_emit_preedit(pl, ime->pending.preedit, ime->pending.preedit_cursor_begin,
                        ime->pending.preedit_cursor_end);
    memset(&ime->pending, 0, sizeof ime->pending);
}

/* The interface is bound at v1, so the v2-only events below never arrive
 * today. They are still filled in: libwayland aborts the process when any
 * event hits a NULL listener slot, so raising the bind version later must not
 * be the difference between working IME and a crash. */
static void ti_action(void *data, struct zwp_text_input_v3 *ti, uint32_t action, uint32_t serial) {
    (void)data;
    (void)ti;
    (void)action;
    (void)serial;
}

static void ti_language(void *data, struct zwp_text_input_v3 *ti, const char *language) {
    (void)data;
    (void)ti;
    (void)language;
}

static void ti_preedit_hint(void *data, struct zwp_text_input_v3 *ti, uint32_t start, uint32_t end,
                            uint32_t hint) {
    (void)data;
    (void)ti;
    (void)start;
    (void)end;
    (void)hint;
}

static const struct zwp_text_input_v3_listener text_input_listener = {
    .enter = ti_enter,
    .leave = ti_leave,
    .preedit_string = ti_preedit,
    .commit_string = ti_commit,
    .delete_surrounding_text = ti_delete_surrounding,
    .done = ti_done,
    .action = ti_action,
    .language = ti_language,
    .preedit_hint = ti_preedit_hint,
};

/* The text input is per-seat; create it lazily so a seat arriving after
 * startup (or returning after a hot-unplug) gets one too. */
void wp_ime_attach(wp_platform *pl) {
    if (pl->ime.input || !pl->ime.manager || !pl->seat)
        return;
    pl->ime.input = zwp_text_input_manager_v3_get_text_input(pl->ime.manager, pl->seat);
    if (pl->ime.input)
        zwp_text_input_v3_add_listener(pl->ime.input, &text_input_listener, pl);
}

/* ------------------------------------------------------------------ */
/*  Per-frame IM evaluation (text-input-v3)                              */
/* ------------------------------------------------------------------ */

/* The host identifies the focused editor each frame. A field switch does
 * not cause a keyboard or surface leave, but requires a new IME session. */
void wp_ime_update(wp_platform *pl) {
    wp_ime_state *ime = &pl->ime;
    if (!ime->input)
        return;
    const portico_window_text_context *ctx = &pl->ui_frame.text;
    if (!pl->ui || !pl->kb_focused || !ime->surface || !ctx->utf8 || ctx->password) {
        if (ime->active)
            im_deactivate(pl);
        return;
    }

    const surrounding_text text = im_surrounding(ctx);
    const bool supported = text.bytes != nullptr;
    if (ime->active && (ime->field_id != ctx->field_id || ime->multiline != ctx->multiline ||
                        ime->has_surrounding != supported))
        im_deactivate(pl);

    if (!ime->active) {
        ime->field_id = ctx->field_id;
        ime->multiline = ctx->multiline;
        ime->has_surrounding = supported;
        ime->enabled_serial = ime->serial + 1;
        zwp_text_input_v3_enable(ime->input);
        zwp_text_input_v3_set_content_type(ime->input,
                                           ctx->multiline ? ZWP_TEXT_INPUT_V3_CONTENT_HINT_MULTILINE
                                                          : ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE,
                                           ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL);
    }

    bool changed = im_report_surrounding(ime, text);
    const portico_window_rect caret = ctx->caret;
    if (caret.w > 0.0f) {
        const int32_t x = (int32_t)caret.x, y = (int32_t)caret.y;
        const int32_t w = (int32_t)caret.w, h = (int32_t)caret.h;
        if (!ime->cursor_valid || x != ime->cursor_x || y != ime->cursor_y || w != ime->cursor_w ||
            h != ime->cursor_h) {
            ime->cursor_x = x;
            ime->cursor_y = y;
            ime->cursor_w = w;
            ime->cursor_h = h;
            ime->cursor_valid = true;
            zwp_text_input_v3_set_cursor_rectangle(ime->input, x, y, w, h);
            changed = true;
        }
    }
    if (!ime->active || changed)
        im_commit(ime);
    ime->active = true;
}

void wp_ime_lost_focus(wp_platform *pl) {
    im_deactivate(pl);
}

void wp_ime_drain(wp_platform *pl, portico_window_input *in) {
    wp_ime_state *ime = &pl->ime;
    in->ime_delete_before = ime->delete_before;
    in->ime_delete_after = ime->delete_after;
    in->ime_field_id = ime->edit_field;
    if (!in->ime_field_id && in->preedit_utf8[0])
        in->ime_field_id = ime->field_id;
    ime->delete_before = ime->delete_after = 0;
    ime->edit_field = 0;
}

/* Hot unplug and final shutdown both retire this seat's protocol object.
 * The manager remains usable when a replacement seat appears. */
void wp_ime_detach(wp_platform *pl) {
    if (pl->ime.input)
        zwp_text_input_v3_destroy(pl->ime.input);
    im_clear_preedit(&pl->acc);
    pl->ime = (wp_ime_state){.manager = pl->ime.manager};
}
