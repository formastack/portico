/*
 * Bindgen translation unit. Pulls the full public surface of ui.
 * <portico/ui.h> already includes the gfx core/math/canvas headers it needs
 * (ui depends on gfx via pkg-config Requires: optics-gfx); the ui
 * icon header is listed for completeness.
 */
#include <portico/ui.h>
#include <portico/ui/icon.h>
#include <portico/ui/patterns.h>
