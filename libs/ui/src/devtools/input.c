/* Input tracing and accessibility inspection. */
#include "../internal.h"
#include "panels.h"
#include <portico/ui/patterns.h>
#include <stdio.h>

const char *portico_ui__devtools_role_name(portico_ui_role role) {
    switch (role) {
    case PORTICO_UI_ROLE_NONE:
        return "node";
    case PORTICO_UI_ROLE_GROUP:
        return "group";
    case PORTICO_UI_ROLE_LABEL:
        return "label";
    case PORTICO_UI_ROLE_BUTTON:
        return "button";
    case PORTICO_UI_ROLE_CHECKBOX:
        return "checkbox";
    case PORTICO_UI_ROLE_SLIDER:
        return "slider";
    case PORTICO_UI_ROLE_DISCLOSURE:
        return "disclosure";
    case PORTICO_UI_ROLE_SCROLLAREA:
        return "scroll";
    case PORTICO_UI_ROLE_TEXTFIELD:
        return "textfield";
    case PORTICO_UI_ROLE_TEXTAREA:
        return "textarea";
    case PORTICO_UI_ROLE_MENU:
        return "menu";
    case PORTICO_UI_ROLE_RADIO:
        return "radio";
    case PORTICO_UI_ROLE_DIALOG:
        return "dialog";
    case PORTICO_UI_ROLE_PROGRESS:
        return "progress";
    case PORTICO_UI_ROLE_TABLE:
        return "table";
    case PORTICO_UI_ROLE_ROW:
        return "row";
    case PORTICO_UI_ROLE_MENUITEM:
        return "menuitem";
    case PORTICO_UI_ROLE_LINK:
        return "link";
    case PORTICO_UI_ROLE_COLUMN_HEADER:
        return "columnheader";
    case PORTICO_UI_ROLE_TREE:
        return "tree";
    case PORTICO_UI_ROLE_TREEITEM:
        return "treeitem";
    }
    return "node";
}

static const char *key_name(int key, char *buf, size_t cap) {
    switch (key) {
    case PORTICO_UI_KEY_ESCAPE:
        return "Esc";
    case PORTICO_UI_KEY_TAB:
        return "Tab";
    case PORTICO_UI_KEY_RETURN:
        return "Return";
    case PORTICO_UI_KEY_BACKSPACE:
        return "Backspace";
    case PORTICO_UI_KEY_DELETE:
        return "Delete";
    case PORTICO_UI_KEY_LEFT:
        return "Left";
    case PORTICO_UI_KEY_RIGHT:
        return "Right";
    case PORTICO_UI_KEY_HOME:
        return "Home";
    case PORTICO_UI_KEY_END:
        return "End";
    case PORTICO_UI_KEY_UP:
        return "Up";
    case PORTICO_UI_KEY_DOWN:
        return "Down";
    default:
        if (key >= PORTICO_UI_KEY_F1 && key <= PORTICO_UI_KEY_F12) {
            snprintf(buf, cap, "F%d", key - PORTICO_UI_KEY_F1 + 1);
            return buf;
        }
        if (key >= 0x20 && key <= 0x7e) {
            snprintf(buf, cap, "%c", (char)key);
            return buf;
        }
        snprintf(buf, cap, "#%d", key);
        return buf;
    }
}

/* ---- Panel 4: Input & A11y ---------------------------------------- */

typedef struct dt_a11y_ctx {
    portico_ui *ui;
    portico_ui_devtools_state *st;
    uint32_t emitted;
} dt_a11y_ctx;

static void dt_a11y_visit(const portico_ui_semantics *s, optics_gfx_rect bounds, portico_ui_id id,
                          portico_ui_id parent, void *user) {
    (void)parent;
    dt_a11y_ctx *ctx = user;
    if (ctx->emitted >= 20)
        return;
    ctx->emitted++;
    char line[160];
    snprintf(line, sizeof line, "%s \"%s\"  (%.0f, %.0f)##dt_a11y_%llx",
             portico_ui__devtools_role_name(s->role), s->name ? s->name : "", (double)bounds.x,
             (double)bounds.y, (unsigned long long)id);
    if (portico_ui_selectable(ctx->ui,
                              &(portico_ui_selectable_opts){
                                  .label = line,
                                  .selected = id == ctx->st->selected,
                              })
            .clicked) {
        ctx->st->selected = id;
        ctx->st->panel = PORTICO_UI_DEVTOOLS_ELEMENTS;
    }
}

void portico_ui__devtools_input_a11y(portico_ui *ui, const dt_palette *p,
                                     portico_ui_devtools_state *st) {
    if (!portico_ui_scroll_begin(
            ui, &(portico_ui_scroll_opts){.box = {.id = "dt_input_sc", .flex = 1.0f}}))
        return;

    portico_ui_stats s = {};
    (void)portico_ui_get_stats(ui, &s);

    portico_ui_column_begin(ui,
                            &(portico_ui_layout_opts){.gap = 8.0f, .cross = PORTICO_UI_STRETCH});

    /* Live Focus / Active / Mods card. */
    portico_ui__devtools_card_begin(ui, p, "dt_focus_card");
    portico_ui__devtools_section_header(ui, p, "LIVE INTERACTION");

    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.gap = 6.0f, .cross = PORTICO_UI_CENTER});
    char lbl[64];
    snprintf(lbl, sizeof lbl, "Focus: 0x%08llx##dt_jump_f",
             (unsigned long long)(s.focused_id & 0xffffffffu));
    if (portico_ui_button(ui, &(portico_ui_button_opts){.label = lbl,
                                                        .variant = PORTICO_UI_BUTTON_SUBTLE,
                                                        .box = {.disabled = s.focused_id == 0}})
            .clicked) {
        st->selected = s.focused_id;
        st->panel = PORTICO_UI_DEVTOOLS_ELEMENTS;
    }
    snprintf(lbl, sizeof lbl, "Active: 0x%08llx##dt_jump_a",
             (unsigned long long)(s.active_id & 0xffffffffu));
    if (portico_ui_button(ui, &(portico_ui_button_opts){.label = lbl,
                                                        .variant = PORTICO_UI_BUTTON_SUBTLE,
                                                        .box = {.disabled = s.active_id == 0}})
            .clicked) {
        st->selected = s.active_id;
        st->panel = PORTICO_UI_DEVTOOLS_ELEMENTS;
    }
    portico_ui_close(ui);

    snprintf(lbl, sizeof lbl, "(%.0f, %.0f)   overlays: %u", (double)ui->input.cursor.x,
             (double)ui->input.cursor.y, s.open_overlays);
    portico_ui__devtools_kv_row(ui, p, "Pointer", lbl);

    /* Modifier pills. */
    portico_ui_row_begin(ui, &(portico_ui_layout_opts){.gap = 4.0f});
    static const struct {
        const char *name;
        uint32_t bit;
    } MODS[4] = {
        {"CTRL", PORTICO_UI_MOD_CTRL},
        {"SHIFT", PORTICO_UI_MOD_SHIFT},
        {"ALT", PORTICO_UI_MOD_ALT},
        {"SUPER", PORTICO_UI_MOD_SUPER},
    };
    for (uint32_t i = 0; i < 4; ++i) {
        const bool held = (ui->input.mods & MODS[i].bit) != 0;
        portico_ui_badge(ui, &(portico_ui_badge_opts){
                                 .text = MODS[i].name,
                                 .tone = held ? p->blue : p->text_muted,
                                 .quiet = !held,
                             });
    }
    portico_ui_close(ui);
    portico_ui_close(ui);

    /* Recent key presses. */
    portico_ui__devtools_card_begin(ui, p, "dt_keys_card");
    portico_ui__devtools_section_header(ui, p, "RECENT KEYS");
    if (st->key_trace_count == 0) {
        portico_ui_label(ui,
                         &(portico_ui_label_opts){
                             .text = "No key events recorded yet.",
                             .size = 11.5f,
                             .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_muted}},
                         });
    } else {
        const uint32_t show = st->key_trace_count < 5 ? st->key_trace_count : 5;
        for (uint32_t i = 0; i < show; ++i) {
            const uint32_t idx = (st->key_trace_head + PORTICO_UI_DEVTOOLS_KEY_TRACE_LEN - 1u - i) %
                                 PORTICO_UI_DEVTOOLS_KEY_TRACE_LEN;
            const portico_ui_devtools_key_trace *kt = &st->key_trace[idx];
            char kbuf[16], kstr[32], vstr[64];
            snprintf(kstr, sizeof kstr, "#%llu", (unsigned long long)kt->generation);
            snprintf(vstr, sizeof vstr, "[%s]  mods 0x%x%s", key_name(kt->key, kbuf, sizeof kbuf),
                     kt->mods, kt->repeat ? " (repeat)" : "");
            portico_ui__devtools_kv_row(ui, p, kstr, vstr);
        }
    }
    portico_ui_close(ui);

    /* Live-region announcements. */
    portico_ui__devtools_card_begin(ui, p, "dt_ann_card");
    portico_ui__devtools_section_header(ui, p, "LIVE-REGION ANNOUNCEMENTS");
    if (st->announce_count == 0) {
        portico_ui_label(ui,
                         &(portico_ui_label_opts){
                             .text = "No announcements drained yet.",
                             .size = 11.5f,
                             .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_muted}},
                         });
    } else {
        const uint32_t show = st->announce_count < PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN
                                  ? st->announce_count
                                  : PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN;
        for (uint32_t i = 0; i < show; ++i) {
            const uint32_t idx = (st->announce_head + PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN - 1u - i) %
                                 PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN;
            const portico_ui_devtools_announce_entry *ae = &st->announcements[idx];
            portico_ui_row_begin(
                ui, &(portico_ui_layout_opts){.gap = 6.0f, .cross = PORTICO_UI_CENTER});
            const bool assertive = ae->priority == PORTICO_UI_ANNOUNCEMENT_ASSERTIVE;
            portico_ui_badge(ui, &(portico_ui_badge_opts){
                                     .text = assertive ? "ASSERTIVE" : "POLITE",
                                     .tone = assertive ? p->amber : p->blue,
                                     .quiet = !assertive,
                                 });
            portico_ui_label(
                ui,
                &(portico_ui_label_opts){
                    .text = ae->text,
                    .size = 11.5f,
                    .overflow = PORTICO_UI_TEXT_OVERFLOW_ELLIPSIS,
                    .box = {.flex = 1.0f, .style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text}},
                });
            portico_ui_close(ui);
        }
    }
    portico_ui_close(ui);

    /* Semantic tree (clickable to jump to Elements). */
    portico_ui__devtools_card_begin(ui, p, "dt_a11y_card");
    portico_ui__devtools_section_header(ui, p, "SEMANTIC TREE (CLICK TO INSPECT)");
    dt_a11y_ctx actx = {.ui = ui, .st = st};
    portico_ui_accessibility_walk(ui, dt_a11y_visit, &actx);
    if (actx.emitted == 0) {
        portico_ui_label(ui,
                         &(portico_ui_label_opts){
                             .text = "No semantic nodes presented yet.",
                             .size = 11.5f,
                             .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_muted}},
                         });
    }
    portico_ui_close(ui);

    portico_ui_close(ui);
    portico_ui_scroll_end(ui);
}

PORTICO_UI_API void
portico_ui_devtools_record_announcement(portico_ui_devtools_state *state, const char *text,
                                        portico_ui_announcement_priority priority) {
    if (!state || !text || !text[0])
        return;
    portico_ui_devtools_announce_entry *slot = &state->announcements[state->announce_head];
    slot->priority = priority;
    snprintf(slot->text, sizeof slot->text, "%s", text);
    state->announce_head = (state->announce_head + 1u) % PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN;
    if (state->announce_count < PORTICO_UI_DEVTOOLS_ANNOUNCE_LEN)
        state->announce_count++;
}
