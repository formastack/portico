#ifndef PORTICO_UI_RENDER_GHOST_H
#define PORTICO_UI_RENDER_GHOST_H

#include <portico/ui.h>

/* ------------------------------------------------------------------ */
/*  Ghost replay (ADR-0078)                                           */
/*                                                                    */
/*  A leaving subtree's pixels come from a deep snapshot taken at its  */
/*  last live portico_ui_end (cmds + geometry, copied out of the per-frame   */
/*  arena into portico_ui__alloc memory so it survives the reset). The host  */
/*  re-pins it each frame with portico_ui_set_ghost(id, alpha); unrefreshed  */
/*  ghosts count down and expire. Ghosts paint after live content in   */
/*  their band, never hit-test/focus/a11y, and never create canvas     */
/*  display-list records.                                              */
/* ------------------------------------------------------------------ */

typedef struct portico_ui_ghost_node {
    optics_gfx_rect final_rect;
    bool is_scroll;
    float scroll_gutter;
    float opacity;
    optics_gfx_rect place_bounds;
    bool has_place_bounds;
    bool has_frame_clip;
    optics_gfx_rect frame_clip;
    struct portico_ui_draw_cmd *cmds; /* owned deep copy */
    uint32_t cmd_count;
    struct portico_ui_ghost_node *first_child;
    struct portico_ui_ghost_node *next_sibling;
} portico_ui_ghost_node;

typedef struct portico_ui_ghost {
    portico_ui_id root_id;
    portico_ui_band band;
    uint32_t frames_left;
    float alpha;
    bool refreshed_this_frame;
    portico_ui_ghost_node *root; /* NULL = slot unused */
} portico_ui_ghost;

/* portico_ui_end (after mark_dirty): capture leaving subtrees. Called with the
 * store walk complete; snapshots roots whose subtree had commands. */
void portico_ui__ghost_capture(portico_ui *ui);

/* portico_ui_begin: clear the per-frame refresh marks (ghosts survive the arena
 * reset; the countdown/expiry runs at portico_ui_end). */
void portico_ui__ghost_begin_frame(portico_ui *ui);

/* portico_ui_end tail: expire ghosts the host did not refresh this frame. */
void portico_ui__ghost_end_frame(portico_ui *ui);

/* render: paint ghosts in band order after the live tree. */
optics_gfx_result portico_ui__ghost_compile(portico_ui *ui, optics_gfx_encoder *encoder);

/* destroy: free every snapshot. */
void portico_ui__ghost_destroy(portico_ui *ui);

/* True while any ghost exists — repaint-pending for hosts. */
bool portico_ui__ghost_active(const portico_ui *ui);

#endif
