/* a11y_stub.c — fallback when libsystemd is not available.
 *
 * All portico_window_a11y_* entry points report the bridge as unavailable. Callers
 * fall back to the contract-only behaviour: the ui semantic tree still
 * exists and is walked per frame, but no AT-SPI client sees it.
 */

#include "a11y/a11y_internal.h"

#ifndef PORTICO_WINDOW_HAVE_ATSPI

#include <portico/window/a11y.h>

/* The capability answer is this symbol, not a table literal (ADR-0191). */
const bool portico_window_a11y_bridge_present = false;

PORTICO_WINDOW_API int portico_window_a11y_init(void) {
    return -1;
}
PORTICO_WINDOW_API bool portico_window_a11y_is_active(void) {
    return false;
}
PORTICO_WINDOW_API int portico_window_a11y_update(const portico_window_ui_host *ui) {
    (void)ui;
    return -1;
}
PORTICO_WINDOW_API void portico_window_a11y_shutdown(void) { /* no-op */ }

/* Stub: no bridge → nothing to poll/pump. */
int portico_window_a11y__fd(void) {
    return -1;
}
short portico_window_a11y__poll_events(void) {
    return 0;
}
void portico_window_a11y__pump(void) { /* no-op */ }

#endif /* !PORTICO_WINDOW_HAVE_ATSPI */
