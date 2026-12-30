/*
 * ui/icon.h — format-agnostic vector icon descriptors and per-context registry.
 *
 * Icons are represented as pure vector path commands in a 24x24 logical box
 * with optional per-shape paint runs. Portico intentionally does not parse SVG
 * or bundle third-party icon packs: callers submit vector geometry directly
 * (generated at build time, built procedurally, or translated from any external
 * format library) and register it per `portico_ui` context.
 *
 * Only two minimal geometric chrome glyph families (directional chevrons for
 * built-in disclosure/sort controls, plus a check mark for boolean controls)
 * are built in. `PORTICO_UI_ICON_NONE` is 0 so C23 `{}` zero-initialization
 * always means "no icon".
 */

#ifndef PORTICO_UI_ICON_H
#define PORTICO_UI_ICON_H

#include <optics/gfx/core.h>
#include <optics/gfx/math.h>
#include <portico/ui/export.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct portico_ui portico_ui;

/* Built-in geometric chrome glyphs + sentinel. Runtime-registered icons carry
 * context-scoped generational handles (`>= 0x10000u`). */
typedef enum portico_ui_icon_id : uint32_t {
    PORTICO_UI_ICON_NONE = 0,
    PORTICO_UI_ICON_CHEVRON_UP = 1,
    PORTICO_UI_ICON_CHEVRON_DOWN = 2,
    PORTICO_UI_ICON_CHEVRON_LEFT = 3,
    PORTICO_UI_ICON_CHEVRON_RIGHT = 4,
    PORTICO_UI_ICON_CHECK = 5,
    PORTICO_UI_ICON_BUILTIN_COUNT = 6,
} portico_ui_icon_id;

/* Primitive vector command verbs in a 24x24 icon coordinate space. */
typedef enum portico_ui_icon_cmd_kind : uint8_t {
    PORTICO_UI_ICON_CMD_MOVE = 0,   /* params: x, y */
    PORTICO_UI_ICON_CMD_LINE = 1,   /* params: x, y */
    PORTICO_UI_ICON_CMD_CUBIC = 2,  /* params: c1x, c1y, c2x, c2y, x, y */
    PORTICO_UI_ICON_CMD_QUAD = 3,   /* params: cx, cy, x, y */
    PORTICO_UI_ICON_CMD_CLOSE = 4,  /* no params */
    PORTICO_UI_ICON_CMD_CIRCLE = 5, /* params: cx, cy, r */
    PORTICO_UI_ICON_CMD_RECT = 6,   /* params: x, y, w, h */
} portico_ui_icon_cmd_kind;

/* How a vector command range is painted. */
typedef enum portico_ui_icon_paint : uint8_t {
    PORTICO_UI_ICON_PAINT_STROKE = 0,
    PORTICO_UI_ICON_PAINT_FILL = 1,
} portico_ui_icon_paint;

typedef struct portico_ui_icon_cmd {
    portico_ui_icon_cmd_kind kind;
    uint8_t _pad[3];
    float params[6];
} portico_ui_icon_cmd;

/* A contiguous sub-range of an icon's command stream painted with its own
 * colour and fill/stroke mode. `color == 0` follows the widget/theme
 * foreground colour; non-zero is a straight sRGB `optics_gfx_color`
 * (0xAARRGGBB). */
typedef struct portico_ui_icon_run {
    uint32_t first_cmd;
    uint32_t count;
    optics_gfx_color color;
    portico_ui_icon_paint paint;
    uint8_t _pad[3];
} portico_ui_icon_run;

/* Immutable vector icon description in a 24x24 logical box. When `runs` is
 * nullptr (or `run_count == 0`), the entire command stream is painted as one
 * theme-coloured run using `paint`. */
typedef struct portico_ui_icon_desc {
    const portico_ui_icon_cmd *cmds;
    uint32_t count;
    const portico_ui_icon_run *runs;
    uint32_t run_count;
    portico_ui_icon_paint paint;
    uint8_t _pad[3];
} portico_ui_icon_desc;

/* Register a vector icon on `ui`. Deep-copies `desc->cmds` and `desc->runs`
 * into context-owned memory so the caller's buffers need not outlive the call.
 * Returns `PORTICO_UI_ICON_NONE` on invalid input or allocation failure. */
OPTICS_GFX_NODISCARD PORTICO_UI_API portico_ui_icon_id
portico_ui_icon_register(portico_ui *ui, const portico_ui_icon_desc *desc);

/* Unregister a runtime icon previously returned by `portico_ui_icon_register`,
 * reclaiming its storage and invalidating cached coverage masks. Passing
 * `PORTICO_UI_ICON_NONE`, a built-in id, or an already-unregistered id is a
 * safe no-op. */
PORTICO_UI_API void portico_ui_icon_unregister(portico_ui *ui, portico_ui_icon_id id);

/* Resolve an icon id (built-in or registered on `ui`) to its descriptor, or
 * nullptr if unknown. Built-in chrome ids resolve even when `ui == nullptr`.
 * The returned pointer stays valid until the icon is unregistered or `ui` is
 * released. */
PORTICO_UI_API const portico_ui_icon_desc *portico_ui_icon_info(const portico_ui *ui,
                                                                portico_ui_icon_id id);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_UI_ICON_H */
