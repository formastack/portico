/*
 * window/a11y.h — platform-agnostic accessibility bridge (ADR-0035, ADR-0103).
 *
 * Bridges the live UI semantic tree (portico_window_ui_host.a11y_walk) to the host
 * operating system's assistive technology subsystem:
 *   - Linux: Asynchronous AT-SPI2 over D-Bus
 *   - Windows: Microsoft UI Automation (UIA) Provider
 *   - macOS: Apple NSAccessibility protocol elements
 *
 * Concurrency & Performance Invariants (ADR-0103):
 *   1. Zero Blocking on Startup: All host discovery and registry handshakes
 *      are asynchronous or fail-fast (<= 50ms). Never stalls the main thread,
 *      window mapping, or swapchain frame pacing.
 *   2. Zero Cost When Inactive: If no screen reader or assistive technology
 *      client is monitoring the desktop session, portico_window_a11y_is_active() reports
 *      false, allowing callers to bypass tree diffing and IPC serialization.
 *   3. Thread-Affine: All entry points run on the main UI thread, serialized
 *      with frame composition and the UI frame.
 */
#ifndef PORTICO_WINDOW_A11Y_H
#define PORTICO_WINDOW_A11Y_H

#include <optics/gfx/math.h>
#include <portico/window/loop.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================== */
/*  Semantic model                                                     */
/* ================================================================== */

/* Stable identity of one semantic node; 0 == none. */
typedef uint64_t portico_window_node_id;

typedef enum portico_window_role : uint32_t {
    PORTICO_WINDOW_ROLE_NONE = 0, /* decorative; not surfaced to assistive tech */
    PORTICO_WINDOW_ROLE_GROUP,
    PORTICO_WINDOW_ROLE_LABEL,
    PORTICO_WINDOW_ROLE_BUTTON,
    PORTICO_WINDOW_ROLE_CHECKBOX,
    PORTICO_WINDOW_ROLE_SLIDER,
    PORTICO_WINDOW_ROLE_DISCLOSURE,
    PORTICO_WINDOW_ROLE_SCROLLAREA,
    PORTICO_WINDOW_ROLE_TEXTFIELD,
    PORTICO_WINDOW_ROLE_TEXTAREA,
    PORTICO_WINDOW_ROLE_MENU,
    PORTICO_WINDOW_ROLE_RADIO,
    PORTICO_WINDOW_ROLE_DIALOG,
    PORTICO_WINDOW_ROLE_PROGRESS, /* read-only value, not a slider */
    PORTICO_WINDOW_ROLE_TABLE,
    PORTICO_WINDOW_ROLE_ROW,
    PORTICO_WINDOW_ROLE_MENUITEM,
    PORTICO_WINDOW_ROLE_LINK,
    PORTICO_WINDOW_ROLE_COLUMN_HEADER, /* sortable column of a TABLE   */
    PORTICO_WINDOW_ROLE_TREE,          /* hierarchical container            */
    PORTICO_WINDOW_ROLE_TREEITEM,      /* a row of a TREE (not a TABLE ROW) */
} portico_window_role;

/* State bits for portico_window_semantics.flags. */
enum : uint32_t {
    PORTICO_WINDOW_A11Y_FOCUSED = 1u << 0,
    PORTICO_WINDOW_A11Y_DISABLED = 1u << 1,
    PORTICO_WINDOW_A11Y_CHECKED = 1u << 2,
    PORTICO_WINDOW_A11Y_EXPANDED = 1u << 3,
    PORTICO_WINDOW_A11Y_READONLY = 1u << 4,
    PORTICO_WINDOW_A11Y_SELECTED = 1u << 5,
};

typedef struct portico_window_semantics {
    portico_window_role role;
    const char *name;  /* accessible name; valid for the duration of the visit */
    const char *value; /* slider readout, field contents, ...                  */
    uint32_t flags;
    /* Secondary text (AT-SPI Accessible.Description, UIA HelpText, AXHelp).
     * Appended so the existing field offsets stay put (api.md policy). */
    const char *description;
} portico_window_semantics;

/* Visitor for one semantic node, in pre-order, with its solved bounds
 * (logical px) and its nearest semantic ancestor. */
typedef void (*portico_window_a11y_visit_fn)(const portico_window_semantics *s,
                                             optics_gfx_rect bounds, portico_window_node_id id,
                                             portico_window_node_id parent, void *user);

/* ================================================================== */
/*  Bridge                                                             */
/* ================================================================== */

/* Initialise the accessibility bridge: connects to the platform assistive
 * technology infrastructure and registers the root application accessible.
 * Safe to call at application startup before portico_window_run().
 *
 * Returns 0 on success, -1 if the bridge is unavailable on this platform.
 * Asynchronous and fail-soft: never blocks the calling thread on external
 * service activation. */
[[nodiscard]] PORTICO_WINDOW_API int portico_window_a11y_init(void);

/* Query whether an assistive technology client (e.g. screen reader, magnifier,
 * UI test automation) is actively listening for accessibility events.
 * When false, callers may skip detailed semantic tree reconciliation. */
[[nodiscard]] PORTICO_WINDOW_API bool portico_window_a11y_is_active(void);

/* Reconcile the platform accessibility hierarchy with the UI layer's live
 * semantic tree, read through `ui->a11y_walk`. portico_window_run calls this once
 * per frame after `ui->frame`; hosts driving their own loop do the same, on
 * the window main thread.
 *
 * Returns 0 on success, -1 if the bridge is not active. */
[[nodiscard]] PORTICO_WINDOW_API int portico_window_a11y_update(const portico_window_ui_host *ui);

/* Shutdown the bridge and release platform accessibility resources. Safe to
 * call when not running. */
PORTICO_WINDOW_API void portico_window_a11y_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* PORTICO_WINDOW_A11Y_H */
