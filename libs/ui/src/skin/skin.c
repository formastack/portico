/* skin.c — skin dispatch, registry, and the public emission seam
 * (ADR-0059).
 *
 * A migrated widget ends its build by packing a portico_ui_widget_record and
 * calling portico_ui__skin_emit; the skin is the only code that writes draw
 * commands for the widget's chrome. Replacement is context-wide
 * (portico_ui_set_skin); NULL restores the built-in default, which is the
 * pre-skin emission code moved verbatim — default rendering is
 * unchanged. */

#include "skin.h"
#include "../internal.h"
#include "../render/drawlist.h"
#include "../store/node.h"

portico_ui_skin_fn portico_ui_default_skin(portico_ui_widget_kind kind) {
    switch (kind) {
    case PORTICO_UI_WIDGET_LABEL:
        return portico_ui__skin_label;
    case PORTICO_UI_WIDGET_ICON:
        return portico_ui__skin_icon;
    case PORTICO_UI_WIDGET_IMAGE:
        return portico_ui__skin_image;
    case PORTICO_UI_WIDGET_SEPARATOR:
        return portico_ui__skin_separator;
    case PORTICO_UI_WIDGET_BUTTON:
        return portico_ui__skin_button;
    case PORTICO_UI_WIDGET_CHECKBOX:
        return portico_ui__skin_checkbox;
    case PORTICO_UI_WIDGET_SELECTABLE:
        return portico_ui__skin_selectable;
    case PORTICO_UI_WIDGET_SLIDER:
        return portico_ui__skin_slider;
    case PORTICO_UI_WIDGET_TEXTEDIT:
        return portico_ui__skin_textedit;
    default:
        return nullptr;
    }
}

void portico_ui_set_skin(portico_ui *ui, portico_ui_widget_kind kind, portico_ui_skin_fn fn) {
    if (!ui)
        return;
    /* Host-reserved range (ADR-0073): routed to the side table, never the
     * count-sized library arrays. */
    if ((uint32_t)kind >= (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE) {
        uint32_t i = (uint32_t)kind - (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE;
        if (i >= PORTICO_UI_USER_SKIN_MAX)
            return;
        ui->user_skins[i] = fn;
        if (fn) {
            ui->user_skins_userdata[i] = nullptr;
            ui->user_skins_user[i] = nullptr;
        }
        return;
    }
    if (kind >= PORTICO_UI_WIDGET_KIND_COUNT)
        return;
    ui->skins[kind] = fn; /* NULL restores the built-in default */
    if (fn) {
        /* The plain form supersedes a userdata registration for this kind;
         * clearing it keeps "last registration wins" predictable. */
        ui->skins_userdata[kind] = nullptr;
        ui->skins_user[kind] = nullptr;
    }
}

void portico_ui_set_skin_userdata(portico_ui *ui, portico_ui_widget_kind kind,
                                  portico_ui_skin_userdata_fn fn, void *user) {
    if (!ui)
        return;
    if ((uint32_t)kind >= (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE) {
        uint32_t i = (uint32_t)kind - (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE;
        if (i >= PORTICO_UI_USER_SKIN_MAX)
            return;
        ui->user_skins_userdata[i] = fn;
        ui->user_skins_user[i] = user;
        if (fn)
            ui->user_skins[i] = nullptr;
        return;
    }
    if (kind >= PORTICO_UI_WIDGET_KIND_COUNT)
        return;
    ui->skins_userdata[kind] = fn;
    ui->skins_user[kind] = user;
    if (fn)
        ui->skins[kind] = nullptr; /* userdata form wins; see internal.h */
}

void portico_ui__skin_emit(portico_ui *ui, portico_ui_node *n,
                           const portico_ui_widget_record *rec) {
    /* Single-node style probe (ADR-0189/0195): capture the one node the host asked
     * about before dispatching, so the panel reads the style the widget really
     * resolved — not a re-derivation. */
    if (ui->inspect_style && n && n->id == ui->inspect_selected) {
        ui->inspect_capture = (portico_ui_node_style_info){
            .id = n->id,
            .style = rec->style,
            .style_fields = rec->style_fields,
            .text_size = rec->content.text_size,
            .text_weight = rec->content.text_weight,
        };
        ui->inspect_captured = true;
    }

    /* User-kind lookup first (ADR-0073): no built-in default exists there,
     * so a missing host skin means no emission — by design. */
    if ((uint32_t)rec->kind >= (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE) {
        uint32_t i = (uint32_t)rec->kind - (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE;
        if (i >= PORTICO_UI_USER_SKIN_MAX)
            return;
        portico_ui_skin_userdata_fn ufn = ui->user_skins_userdata[i];
        if (ufn) {
            ufn(ui, n, rec, ui->user_skins_user[i]);
            return;
        }
        portico_ui_skin_fn fn = ui->user_skins[i];
        if (fn)
            fn(ui, n, rec);
        return;
    }
    if (rec->kind < PORTICO_UI_WIDGET_KIND_COUNT) {
        portico_ui_skin_userdata_fn ufn = ui->skins_userdata[rec->kind];
        if (ufn) {
            ufn(ui, n, rec, ui->skins_user[rec->kind]);
            return;
        }
    }
    portico_ui_skin_fn fn = nullptr;
    if (rec->kind < PORTICO_UI_WIDGET_KIND_COUNT)
        fn = ui->skins[rec->kind];
    if (!fn)
        fn = portico_ui_default_skin(rec->kind);
    if (fn)
        fn(ui, n, rec);
}

void portico_ui_skin_emit_user(portico_ui *ui, const portico_ui_skin_emit_user_opts *opts) {
    if (!ui || !opts || !opts->node)
        return;
    if ((uint32_t)opts->kind < (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE)
        return; /* built-ins own their emission; see ui.h */
    portico_ui_widget_record rec = opts->rec;
    rec.kind = opts->kind;
    portico_ui__skin_emit(ui, opts->node, &rec);
}

/* ---- per-node scratch (ADR-0061 item 9) ---------------------------- */
/* Mechanism, not animation: the library stores four floats per node so a
 * caller-owned skin can carry its own state; it never integrates anything
 * itself. */

float *portico_ui_skin_scratch(portico_ui *ui, portico_ui_node *node) {
    (void)ui; /* the node already knows its owning context */
    return node ? node->skin_scratch : nullptr;
}

/* ---- public emission seam (the skin's pen) --------------------------
 * Thin wrappers over portico_ui__drawlist_push; the rect/text conventions
 * (zero-size spans, negative text rel.w/h centring) are documented at the
 * declarations in <portico/ui.h>. Built-in skins call portico_ui__drawlist_push
 * directly — they predate the seam and need its full field set. */

void portico_ui_skin_rect(portico_ui *ui, const portico_ui_skin_rect_opts *opts) {
    if (!opts)
        return;
    portico_ui__drawlist_push(ui, opts->node,
                              (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_RECT,
                                                    .rel = opts->rel,
                                                    .color = opts->color,
                                                    .corner_radii = opts->corner_radii,
                                                    .corner_curvature = opts->corner_curvature});
}

void portico_ui_skin_border(portico_ui *ui, const portico_ui_skin_border_opts *opts) {
    if (!opts)
        return;
    portico_ui__drawlist_push(ui, opts->node,
                              (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_BORDER,
                                                    .rel = opts->rel,
                                                    .color = opts->color,
                                                    .corner_radii = opts->corner_radii,
                                                    .corner_curvature = opts->corner_curvature,
                                                    .width = opts->width});
}

void portico_ui_skin_text(portico_ui *ui, const portico_ui_skin_text_opts *opts) {
    if (!opts)
        return;
    portico_ui__drawlist_push(ui, opts->node,
                              (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_TEXT,
                                                    .rel = opts->rel,
                                                    .color = opts->color,
                                                    .text = opts->utf8,
                                                    .text_size = opts->size_px,
                                                    .text_weight = opts->weight,
                                                    .text_overflow = opts->overflow,
                                                    .text_fit_inset = opts->fit_inset});
}

void portico_ui_skin_icon(portico_ui *ui, const portico_ui_skin_icon_opts *opts) {
    if (!opts)
        return;
    portico_ui__drawlist_push(ui, opts->node,
                              (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_ICON,
                                                    .rel = opts->rel,
                                                    .color = opts->color,
                                                    .width = opts->stroke,
                                                    .icon_id = opts->icon});
}

void portico_ui_skin_clip_push(portico_ui *ui, const portico_ui_skin_clip_push_opts *opts) {
    if (!opts)
        return;
    portico_ui__drawlist_push(
        ui, opts->node, (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_CLIP_PUSH, .rel = opts->rel});
}

void portico_ui_skin_clip_pop(portico_ui *ui, portico_ui_node *node) {
    portico_ui__drawlist_push(
        ui, node, (portico_ui_draw_cmd){.kind = PORTICO_UI_DRAW_CLIP_POP, .rel = {0, 0, 0, 0}});
}
