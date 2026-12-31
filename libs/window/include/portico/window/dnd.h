/*
 * window/dnd.h — Cross-platform Drag-and-Drop (DnD) Subsystem.
 *
 * Provides cross-process drag source initiation and drop target reception.
 * See ADR-0086 for architectural background.
 */

#ifndef PORTICO_WINDOW_DND_H
#define PORTICO_WINDOW_DND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== */
/*  Visibility                                                        */
/* ================================================================== */

#if defined(_WIN32) && !defined(PORTICO_WINDOW_STATIC)
#ifdef PORTICO_WINDOW_BUILDING
#define PORTICO_WINDOW_API __declspec(dllexport)
#else
#define PORTICO_WINDOW_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define PORTICO_WINDOW_API __attribute__((visibility("default")))
#else
#define PORTICO_WINDOW_API
#endif

/* ================================================================== */
/*  Drag-and-Drop Actions & Types                                     */
/* ================================================================== */

/* Operations supported during drag / requested upon drop. */
typedef enum portico_window_dnd_action : uint32_t {
    PORTICO_WINDOW_DND_ACTION_NONE = 0,
    PORTICO_WINDOW_DND_ACTION_COPY = 1u << 0,
    PORTICO_WINDOW_DND_ACTION_MOVE = 1u << 1,
    PORTICO_WINDOW_DND_ACTION_LINK = 1u << 2,
    PORTICO_WINDOW_DND_ACTION_ASK = 1u << 3,
} portico_window_dnd_action;

/* Well-known MIME formats for data exchange. */
#define PORTICO_WINDOW_DND_MIME_TEXT_PLAIN "text/plain;charset=utf-8"
#define PORTICO_WINDOW_DND_MIME_TEXT_URI "text/uri-list"
#define PORTICO_WINDOW_DND_MIME_IMAGE_PNG "image/png"

/* Callbacks invoked for outgoing drag sources. */
typedef struct portico_window_dnd_source_callbacks {
    /* Called when a target requests payload data for a negotiated MIME type.
     * On Wayland the callback takes ownership of `write_fd`. Close it after
     * writing, including on failure. Copy the borrowed MIME string before
     * returning if the transfer continues on another thread. */
    void (*provide_data)(const char *mime, int write_fd, void *user);

    /* Called when the drop completes successfully with the negotiated action. */
    void (*finished)(portico_window_dnd_action action_performed, void *user);

    /* Called when the drag is cancelled without a drop. */
    void (*cancelled)(void *user);

    /* Optional user context pointer passed to callbacks. */
    void *user;
} portico_window_dnd_source_callbacks;

/* Drag source specification passed to portico_window_dnd_start(). */
typedef struct portico_window_dnd_source {
    /* Bitmask of allowed actions (e.g. PORTICO_WINDOW_DND_ACTION_COPY |
     * PORTICO_WINDOW_DND_ACTION_MOVE). */
    uint32_t actions;

    /* Array of offered MIME type strings. */
    const char *const *mime_types;
    uint32_t mime_count;

    /* Borrowed nonempty UTF-8 without embedded NULs. The backend copies
     * static text during start. Wayland also supports provide_data. */
    const char *static_text;
    size_t static_text_len;

    /* Callbacks for dynamic/streamed data provision. */
    portico_window_dnd_source_callbacks callbacks;
} portico_window_dnd_source;

/* ================================================================== */
/*  API Functions                                                     */
/* ================================================================== */

/* Start an outgoing drag session on the current active window.
 * Supply at least one supported final action. Wayland needs a primary
 * grab and data device manager v3. Return 0 on start, -1 on rejection.
 * Completion can occur within the call. Keep callback state alive until
 * completion or window teardown. */
[[nodiscard]] PORTICO_WINDOW_API int
portico_window_dnd_start(const portico_window_dnd_source *source);

/* Query whether an outgoing or incoming drag session is currently active. */
PORTICO_WINDOW_API bool portico_window_dnd_is_active(void);

/* Request cancellation of the active outgoing drag. A native event loop
 * can complete this asynchronously. Keep the callback state alive. */
PORTICO_WINDOW_API void portico_window_dnd_cancel(void);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_DND_H */
