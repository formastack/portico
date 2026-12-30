#ifndef PORTICO_UI_RENDER_REPLAY_H
#define PORTICO_UI_RENDER_REPLAY_H

#include "drawlist.h"

/* Both live and frozen commands are relative to their node's box. */
typedef struct portico_ui_replay_batch {
    optics_gfx_rect box, clip;
    const portico_ui_draw_cmd *cmds;
    uint32_t count;
    float alpha;
} portico_ui_replay_batch;

optics_gfx_result portico_ui__compile_commands(portico_ui *ui, optics_gfx_encoder *encoder,
                                               const portico_ui_replay_batch *batch);
optics_gfx_result portico_ui__compile_visuals(portico_ui *ui, optics_gfx_display_list **out_list);

#endif
