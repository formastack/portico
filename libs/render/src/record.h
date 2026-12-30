#ifndef PORTICO_RENDER_RECORD_H
#define PORTICO_RENDER_RECORD_H

#include "ui_host.h"

[[nodiscard]] static inline optics_gfx_result portico_render_record(portico_render_record_fn record,
                                                                    float scale, void *user,
                                                                    optics_gfx_display_list **out) {
    *out = nullptr;
    if (!record)
        return OPTICS_GFX_OK;
    optics_gfx_encoder *enc = nullptr;
    optics_gfx_result result = optics_gfx_encoder_create(&(optics_gfx_encoder_desc){}, &enc);
    if (result != OPTICS_GFX_OK)
        return result;
    record(enc, scale, user);
    result = optics_gfx_encoder_finish(enc, out);
    optics_gfx_encoder_destroy(enc);
    return result;
}

/* Native, offscreen GPU and CPU passes replay in the same order. End
 * every opened pass, preserving an earlier recording or snapshot error. */
[[nodiscard]] static inline optics_gfx_result
portico_render_replay(optics_gfx_canvas *canvas, const optics_gfx_canvas_pass_desc *pass,
                      const optics_gfx_display_list *list, const portico_render_host *ui,
                      const portico_render_snapshot *snapshot) {
    optics_gfx_result result = optics_gfx_canvas_begin(canvas, pass);
    if (result != OPTICS_GFX_OK)
        return result;
    if (list)
        result = optics_gfx_canvas_submit_display_list(
            canvas, &(optics_gfx_canvas_submit_display_list_opts){.list = list});
    if (result == OPTICS_GFX_OK && snapshot)
        result = portico_render__ui_snapshot_submit(ui, snapshot, canvas);
    const optics_gfx_result end = optics_gfx_canvas_end(canvas);
    return result == OPTICS_GFX_OK ? end : result;
}

#endif
