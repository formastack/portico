/* Pointer appearance for the active window. All calls are confined to the
 * thread driving portico_window_run. No active native run means no change. */
#ifndef PORTICO_WINDOW_CURSOR_H
#define PORTICO_WINDOW_CURSOR_H

#include <stddef.h>
#include <stdint.h>

/* PORTICO_WINDOW_API lives in <portico/window/loop.h>. Every declaring window header includes
 * it so each header is self-contained: including any single one, alone,
 * must compile (a header that only works when another header happened to
 * be included first is a latent consumer break). */
#include <portico/window/loop.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== */
/*  Cursor enum                                                       */
/* ================================================================== */

/* DEFAULT follows the last UI hint, falling back to the arrow. HIDDEN
 * affects only pointer appearance. Hit testing and motion continue. */
typedef enum : uint32_t {
    PORTICO_WINDOW_CURSOR_DEFAULT = 0, /* arrow                                    */
    PORTICO_WINDOW_CURSOR_TEXT,        /* I-beam — over text the user can edit    */
    PORTICO_WINDOW_CURSOR_POINTER,     /* pointing hand — over clickable elements */
    PORTICO_WINDOW_CURSOR_BUSY,        /* hourglass / spinner — app is working     */
    PORTICO_WINDOW_CURSOR_CROSSHAIR,   /* precise selection (e.g. image crop)     */
    PORTICO_WINDOW_CURSOR_NOT_ALLOWED, /* forbidden action                         */
    PORTICO_WINDOW_CURSOR_RESIZE_EW,   /* horizontal resize                        */
    PORTICO_WINDOW_CURSOR_RESIZE_NS,   /* vertical resize                          */
    PORTICO_WINDOW_CURSOR_GRAB,        /* open hand — grabbable / draggable surface */
    PORTICO_WINDOW_CURSOR_GRABBING,    /* closed hand — actively dragging          */
    PORTICO_WINDOW_CURSOR_RESIZE_NWSE,
    PORTICO_WINDOW_CURSOR_RESIZE_NESW,
    PORTICO_WINDOW_CURSOR_MOVE,
    PORTICO_WINDOW_CURSOR_COPY,
    PORTICO_WINDOW_CURSOR_ZOOM_IN,
    PORTICO_WINDOW_CURSOR_ZOOM_OUT,
    PORTICO_WINDOW_CURSOR_HIDDEN,
} portico_window_cursor;

/* Pin a semantic cursor or pass DEFAULT to follow the hovered widget.
 * Call on the thread that drives portico_window_run. */
PORTICO_WINDOW_API void portico_window_set_cursor(portico_window_cursor cursor);

#define PORTICO_WINDOW_CURSOR_MAX_SCALE 4

/* Dimensions and hotspot are in logical pixels. Supply 1 to 4 consecutive
 * variants starting at 1x. Element i contains width*(i+1) by height*(i+1)
 * tightly packed pixels, premultiplied ARGB8888 in little-endian byte order
 * (B, G, R, A). Set byte_counts[i] to the exact length of variants[i]. */
typedef struct portico_window_cursor_image_opts {
    uint32_t width, height;
    uint32_t hotspot_x, hotspot_y;
    uint32_t count;
    const uint8_t *variants[PORTICO_WINDOW_CURSOR_MAX_SCALE];
    size_t byte_counts[PORTICO_WINDOW_CURSOR_MAX_SCALE];
} portico_window_cursor_image_opts;

/* Replace the image for one shape (including DEFAULT, excluding HIDDEN)
 * without pinning it. Pass nullptr to restore the platform image. The
 * window copies all bytes before return. Invalid input, resource failure
 * or no active native run returns false and preserves the previous image. */
[[nodiscard]] PORTICO_WINDOW_API bool
portico_window_set_cursor_image(portico_window_cursor cursor,
                                const portico_window_cursor_image_opts *opts);

/* Tool IDs expire on release or run teardown. Zero is invalid. */
typedef uint64_t portico_window_cursor_id;

/* Copy an independent tool image in the format above. Returns zero on failure. */
[[nodiscard]] PORTICO_WINDOW_API portico_window_cursor_id
portico_window_cursor_create(const portico_window_cursor_image_opts *opts);

/* Pin a tool until another selection or set_cursor call. Returns false for
 * an unknown ID and leaves the current selection unchanged. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_set_custom_cursor(portico_window_cursor_id id);

/* Free a tool and resume UI hints immediately if it was selected.
 * Expired IDs are harmless. */
PORTICO_WINDOW_API void portico_window_cursor_release(portico_window_cursor_id id);

/* Lock the pointer to the active window and hide the system cursor, delivering
 * unaccelerated relative motion through PORTICO_WINDOW_EVENT_POINTER_DELTA.
 * Passing false releases the lock and restores normal cursor tracking.
 * Returns true if the requested lock state is active after the call.
 * Focus loss, surface leave or teardown releases the lock automatically. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_set_pointer_lock(bool locked);

/* Return true while pointer lock is currently held by the active window. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_pointer_locked(void);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_CURSOR_H */
