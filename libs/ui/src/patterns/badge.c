/* badge.c — status pill (ADR-0188 components).
 *
 * A row container paints the pill and a label inside it carries the text and
 * the LABEL semantics. A label alone cannot be the pill: labels never paint
 * their box's surface atoms, only containers do (layout/tree.c), so a
 * label-only badge drew bare text. */

#include "../internal.h"
#include "../style/style.h"
#include <portico/ui/patterns.h>

PORTICO_UI_API portico_ui_response portico_ui_badge(portico_ui *ui,
                                                    const portico_ui_badge_opts *opts) {
    if (!ui || !opts)
        return (portico_ui_response){};

    const optics_gfx_color tone = opts->tone ? opts->tone : ui->theme.color_accent;
    const uint32_t mine = opts->box.style.fields;

    /* The badge look fills the container's direct surface fields only where
     * the caller set no style atom of its own; an unset direct field lets the
     * caller's atom paint (the container contract), so the caller always wins.
     * In a borderless language, quiet badges use a soft tonal wash rather than
     * a 1px outline; outlined themes (border_width > 0) keep a subtle hairline. */
    const bool outlined = ui->theme.border_width > 0.0f;
    portico_ui_layout_opts pill = {
        .box = opts->box,
        .padding = portico_ui_insets_xy(8.0f, 3.0f),
        .cross = PORTICO_UI_CENTER,
    };
    if (!(mine & PORTICO_UI_STYLE_BG)) {
        pill.bg = opts->quiet ? portico_ui__color_alpha(tone, 0x28u) : tone;
    }
    if (!(mine & PORTICO_UI_STYLE_BORDER) && opts->quiet && outlined)
        pill.border = tone;
    if (!(mine & PORTICO_UI_STYLE_BORDER_WIDTH) && opts->quiet && outlined)
        pill.border_width = ui->theme.border_width;
    if (!(mine & PORTICO_UI_STYLE_CORNER_RADIUS))
        pill.corner_radii = optics_gfx_corner_radii_uniform(999.0f);
    /* Surface atoms are the container's; only the text colour reaches the label. */
    pill.box.style.fields &= ~PORTICO_UI_STYLE_FG;

    /* Filled: WCAG optimal black/white ink against `tone` (matching primary
     * buttons). Quiet: crisp foreground-tinted tone for high legibility on
     * both dark and light surfaces. A caller FG always wins. */
    const optics_gfx_color quiet_fg = portico_ui__lerp_color(tone, ui->theme.color_fg, 0.35f);
    const optics_gfx_color fg = (mine & PORTICO_UI_STYLE_FG)
                                    ? opts->box.style.fg
                                    : (opts->quiet ? quiet_fg : portico_ui__contrast_ink(tone));
    const float size = opts->size > 0.0f ? opts->size : ui->theme.font_size * 0.8f;

    portico_ui_row_begin(ui, &pill);
    portico_ui_fit(ui); /* a pill hugs its text; it never stretches with the parent */
    const portico_ui_response r =
        portico_ui_label(ui, &(portico_ui_label_opts){
                                 .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = fg}},
                                 .text = opts->text ? opts->text : "",
                                 .size = size,
                                 .weight = portico_ui__font_weight_medium(&ui->theme),
                             });
    portico_ui_row_end(ui);
    return r;
}
