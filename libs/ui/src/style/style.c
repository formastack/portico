/* style.c — the style cascade + resolution (ADR-0058, amended ADR-0061).
 *
 * The cascade (ADR-0061 item 2) is one fixed per-field order:
 *
 *      per-call style (portico_ui_box.style, staged as ui->next_style)
 *        > nearest enclosing scope (the portico_ui_push_style stack, folded
 *          bottom-up so the innermost scope wins per field)
 *        > theme
 *
 * portico_ui__style_merge overlays one sparse style on another per field;
 * portico_ui__style_effective folds the scope stack and drains the staged
 * per-call style, producing the *effective* style a widget then measures
 * and resolves against. All three are pure data transforms — the only
 * side effect anywhere is portico_ui__style_effective clearing ui->next_style.
 *
 * portico_ui__style_resolve turns the effective style into a fully concrete
 * portico_ui_style_resolved. Its derivation order (the ONLY adjustment order;
 * widgets must not re-adjust):
 *
 *   1. Fallback — every unset slot takes its theme token:
 *      bg←color_bg, bg_hover←color_hover, bg_pressed←color_active,
 *      fg←color_fg, border←color_border, accent←color_accent, and the
 *      geometry slots from their same-named tokens. `disabled` is always
 *      color_disabled (portico_ui_style has no instance slot for it). The
 *      outline atoms have no theme token: unset resolves to
 *      transparent/0 (no contour).
 *
 *   2. Derivation — hover lift, then pressed deepen, for a cascaded-set
 *      base only: when `bg` is set (by per-call or scope) but `bg_hover`
 *      is not, bg_hover mixes PORTICO_UI_STYLE_HOVER_LIFT of the resolved
 *      foreground into bg; when `bg` is set but `bg_pressed` is not,
 *      bg_pressed mixes PORTICO_UI_STYLE_PRESSED_DEPTH of the foreground into
 *      the *base* bg (not the hover value). This is what makes a
 *      one-colour override self-sufficient: set `bg`, get hover/pressed
 *      feedback for free. A base bg whose alpha is 0 is the caller saying
 *      "no surface" (ADR-0196) and derives nothing. Theme-sourced slots are
 *      never derived over — color_hover and color_active are already explicit
 *      design tokens.
 *
 *   3. Disabled dim — LAST, so it applies on top of the hover/pressed
 *      adjustments: with PORTICO_UI_STATE_DISABLED set, every cascade-sourced
 *      colour slot (set directly or derived in step 2) blends
 *      PORTICO_UI_STYLE_DISABLED_DIM toward `disabled`. Theme-sourced slots are
 *      not dimmed: the theme already carries a designed disabled token and
 *      widgets read `resolved.disabled` for their disabled branches. The
 *      outline atoms are state-independent decoration: never derived,
 *      never dimmed.
 *
 * Consequence, and the reason for the "cascade-only" rules in steps 2–3:
 * with an empty per-call style and an empty scope stack the output is the
 * verbatim theme for EVERY state, so widgets that switched from reading
 * `portico_ui_theme` to reading the resolved style render pixel-identically by
 * construction.
 */

#include "style.h"
#include "../internal.h"

/* Per-field overlay: `over` wins where its mask is set, `base` fills the
 * rest. This one function IS the cascade's "per-field" rule — there is no
 * whole-style replacement anywhere. */
portico_ui_style portico_ui__style_merge(const portico_ui_style *base,
                                         const portico_ui_style *over) {
    portico_ui_style out = *base;
    uint32_t f = over->fields;
    if (f & PORTICO_UI_STYLE_BG)
        out.bg = over->bg;
    if (f & PORTICO_UI_STYLE_BG_HOVER)
        out.bg_hover = over->bg_hover;
    if (f & PORTICO_UI_STYLE_BG_PRESSED)
        out.bg_pressed = over->bg_pressed;
    if (f & PORTICO_UI_STYLE_FG)
        out.fg = over->fg;
    if (f & PORTICO_UI_STYLE_BORDER)
        out.border = over->border;
    if (f & PORTICO_UI_STYLE_ACCENT)
        out.accent = over->accent;
    if (f & PORTICO_UI_STYLE_CORNER_RADIUS)
        out.corner_radius = over->corner_radius;
    if (f & PORTICO_UI_STYLE_BORDER_WIDTH)
        out.border_width = over->border_width;
    if (f & PORTICO_UI_STYLE_PADDING)
        out.padding = over->padding;
    if (f & PORTICO_UI_STYLE_GAP)
        out.gap = over->gap;
    if (f & PORTICO_UI_STYLE_FONT_SIZE)
        out.font_size = over->font_size;
    if (f & PORTICO_UI_STYLE_ICON_SIZE)
        out.icon_size = over->icon_size;
    if (f & PORTICO_UI_STYLE_OUTLINE_COLOR)
        out.outline_color = over->outline_color;
    if (f & PORTICO_UI_STYLE_OUTLINE_WIDTH)
        out.outline_width = over->outline_width;
    out.fields = base->fields | over->fields;
    return out;
}

/* The folded scope stack: bottom entry first, so the NEAREST enclosing
 * scope wins per field (ADR-0061). */
portico_ui_style portico_ui__style_scope_merged(const portico_ui *ui) {
    portico_ui_style acc = portico_ui_style_init();
    for (uint32_t i = 0; i < ui->style_top; i++)
        acc = portico_ui__style_merge(&acc, &ui->style_stack[i]);
    return acc;
}

/* The effective style for the widget currently being built: the staged
 * per-call style (portico_ui_box.style) over the folded scope stack. Drains
 * ui->next_style like the other pending modifiers. */
portico_ui_style portico_ui__style_effective(portico_ui *ui) {
    portico_ui_style inst = ui->next_style;
    ui->next_style = portico_ui_style_init();
    portico_ui_style scope = portico_ui__style_scope_merged(ui);
    return portico_ui__style_merge(&scope, &inst);
}

portico_ui_style_resolved portico_ui__style_resolve(portico_ui *ui, const portico_ui_style *eff,
                                                    const portico_ui_theme *theme, uint32_t state) {
    uint32_t f = eff ? eff->fields : 0;
    portico_ui_style_resolved r;

    /* 1. fallback: unset slots take the theme token */
    r.bg = (f & PORTICO_UI_STYLE_BG) ? eff->bg : theme->color_bg;
    r.bg_hover = (f & PORTICO_UI_STYLE_BG_HOVER) ? eff->bg_hover : theme->color_hover;
    r.bg_pressed = (f & PORTICO_UI_STYLE_BG_PRESSED) ? eff->bg_pressed : theme->color_active;
    r.fg = (f & PORTICO_UI_STYLE_FG) ? eff->fg : theme->color_fg;
    r.border = (f & PORTICO_UI_STYLE_BORDER) ? eff->border : theme->color_border;
    r.accent = (f & PORTICO_UI_STYLE_ACCENT) ? eff->accent : theme->color_accent;
    r.disabled = theme->color_disabled;
    r.corner_radius =
        (f & PORTICO_UI_STYLE_CORNER_RADIUS) ? eff->corner_radius : theme->corner_radius;
    r.border_width = (f & PORTICO_UI_STYLE_BORDER_WIDTH) ? eff->border_width : theme->border_width;
    r.padding = portico_ui__style_padding(eff, theme);
    r.gap = (f & PORTICO_UI_STYLE_GAP) ? eff->gap : theme->gap;
    r.font_size = portico_ui__style_font_size(ui, eff, theme); /* folds in text_scale */
    float theme_icon_size = theme->icon_size > 0.0f ? theme->icon_size : r.font_size;
    r.icon_size = (f & PORTICO_UI_STYLE_ICON_SIZE) ? eff->icon_size : theme_icon_size;

    /* No theme tokens exist for the outline atoms: unset means none. */
    r.outline_color = (f & PORTICO_UI_STYLE_OUTLINE_COLOR) ? eff->outline_color : 0;
    r.outline_width = (f & PORTICO_UI_STYLE_OUTLINE_WIDTH) ? eff->outline_width : 0.0f;

    /* Slots the cascade is responsible for — set directly, or derived
     * below — tracked so the disabled dim (step 3) touches only those. */
    uint32_t sourced =
        f & (PORTICO_UI_STYLE_BG | PORTICO_UI_STYLE_BG_HOVER | PORTICO_UI_STYLE_BG_PRESSED |
             PORTICO_UI_STYLE_FG | PORTICO_UI_STYLE_BORDER | PORTICO_UI_STYLE_ACCENT);

    /* 2. derivation: hover lift, then pressed deepen, off a cascaded bg.
     * A transparent base has nothing to lift: an alpha-0 `bg` means "this
     * widget paints no surface", so deriving a wash over it would invent a
     * surface the caller explicitly declined. */
    const bool lifts = (f & PORTICO_UI_STYLE_BG) && (r.bg >> 24) != 0;
    if (lifts && !(f & PORTICO_UI_STYLE_BG_HOVER)) {
        r.bg_hover = portico_ui__lerp_color(r.bg, r.fg, PORTICO_UI_STYLE_HOVER_LIFT);
        sourced |= PORTICO_UI_STYLE_BG_HOVER;
    }
    if (lifts && !(f & PORTICO_UI_STYLE_BG_PRESSED)) {
        r.bg_pressed = portico_ui__lerp_color(r.bg, r.fg, PORTICO_UI_STYLE_PRESSED_DEPTH);
        sourced |= PORTICO_UI_STYLE_BG_PRESSED;
    }

    /* 3. disabled dim, last: only cascade-sourced colours blend toward
     * the theme's designed disabled colour. */
    if (state & PORTICO_UI_STATE_DISABLED) {
        if (sourced & PORTICO_UI_STYLE_BG)
            r.bg = portico_ui__lerp_color(r.bg, r.disabled, PORTICO_UI_STYLE_DISABLED_DIM);
        if (sourced & PORTICO_UI_STYLE_BG_HOVER)
            r.bg_hover =
                portico_ui__lerp_color(r.bg_hover, r.disabled, PORTICO_UI_STYLE_DISABLED_DIM);
        if (sourced & PORTICO_UI_STYLE_BG_PRESSED)
            r.bg_pressed =
                portico_ui__lerp_color(r.bg_pressed, r.disabled, PORTICO_UI_STYLE_DISABLED_DIM);
        if (sourced & PORTICO_UI_STYLE_FG)
            r.fg = portico_ui__lerp_color(r.fg, r.disabled, PORTICO_UI_STYLE_DISABLED_DIM);
        if (sourced & PORTICO_UI_STYLE_BORDER)
            r.border = portico_ui__lerp_color(r.border, r.disabled, PORTICO_UI_STYLE_DISABLED_DIM);
        if (sourced & PORTICO_UI_STYLE_ACCENT)
            r.accent = portico_ui__lerp_color(r.accent, r.disabled, PORTICO_UI_STYLE_DISABLED_DIM);
    }

    return r;
}
