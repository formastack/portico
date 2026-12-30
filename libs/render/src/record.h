#ifndef PORTICO_RENDER_RECORD_H
#define PORTICO_RENDER_RECORD_H
#include <portico/render.h>
static inline optics_gfx_display_list *portico_render_record(const portico_render_opts *cfg,
                                                             float scale) {
    if (!cfg || !cfg->record)
        return nullptr;
    optics_gfx_encoder *enc = nullptr;
    if (optics_gfx_encoder_create(&(optics_gfx_encoder_desc){}, &enc) != OPTICS_GFX_OK)
        return nullptr;
    cfg->record(enc, scale, cfg->user);
    optics_gfx_display_list *list = nullptr;
    (void)optics_gfx_encoder_finish(enc, &list);
    optics_gfx_encoder_destroy(enc);
    return list;
}

#endif
