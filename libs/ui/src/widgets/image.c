/* image.c — raster texture rendering */

#include "../internal.h"
#include "../skin/skin.h"
#include "../store/node.h"
#include "../style/style.h"

portico_ui_response portico_ui_image(portico_ui *ui, const portico_ui_image_opts *opts) {
    portico_ui_image_opts default_opts = {};
    if (!opts)
        opts = &default_opts;

    portico_ui__apply_box(ui, opts->box);
    ui->next_disabled = false;
    ui->next_error = false;
    portico_ui_style eff = portico_ui__style_effective(ui);

    portico_ui_id nid = portico_ui__gen_id(ui, opts->box.id, nullptr, "image");
    portico_ui_node *n = portico_ui__store_touch(ui, nid);
    if (!n)
        return (portico_ui_response){};

    portico_ui__link_child(ui, n);
    portico_ui__node_box(ui, n, &opts->box);
    n->is_container = false;

    const float img_w = opts->image ? (float)optics_gfx_image_width(opts->image) : 0.0f;
    const float img_h = opts->image ? (float)optics_gfx_image_height(opts->image) : 0.0f;
    const bool has_aspect = img_w > 0.0f && img_h > 0.0f;

    float w = n->fixed_w > 0.0f ? n->fixed_w : opts->width;
    float h = n->fixed_h > 0.0f ? n->fixed_h : opts->height;
    if (w > 0.0f && h <= 0.0f) {
        h = has_aspect ? w * (img_h / img_w) : w;
    } else if (h > 0.0f && w <= 0.0f) {
        w = has_aspect ? h * (img_w / img_h) : h;
    } else if (w <= 0.0f && h <= 0.0f) {
        if (has_aspect) {
            w = img_w;
            h = img_h;
        } else {
            w = portico_ui__style_font_size(ui, &eff, &ui->theme);
            h = w;
        }
    }

    /* Scale proportionally when max bounds clamp an auto/aspect-sized image, so
     * callers setting only `max_width` / `max_height` never squash aspect ratio. */
    if (has_aspect && n->fixed_w <= 0.0f && n->fixed_h <= 0.0f &&
        (opts->width <= 0.0f || opts->height <= 0.0f || opts->fit == PORTICO_UI_IMAGE_CONTAIN)) {
        if (n->max_w > 0.0f && w > n->max_w) {
            const float s = n->max_w / w;
            w = n->max_w;
            h *= s;
        }
        if (n->max_h > 0.0f && h > n->max_h) {
            const float s = n->max_h / h;
            h = n->max_h;
            w *= s;
        }
    }
    n->measured = (optics_gfx_point){w, h};

    portico_ui_style_resolved rs = portico_ui__style_resolve(ui, &eff, &ui->theme, 0);
    portico_ui__skin_emit(ui, n,
                          &(portico_ui_widget_record){
                              .kind = PORTICO_UI_WIDGET_IMAGE,
                              .state = 0,
                              .bounds = {0, 0, w, h},
                              .last_bounds = n->prev_rect,
                              .style = rs,
                              .style_fields = eff.fields,
                              .content =
                                  {
                                      .image = opts->image,
                                      .tint = opts->tint,
                                      .image_fit = opts->fit,
                                      .image_revision = opts->revision,
                                  },
                          });

    portico_ui_response r = (portico_ui_response){.id = nid, .rect = n->prev_rect};
    ui->last_response = r;
    return r;
}
