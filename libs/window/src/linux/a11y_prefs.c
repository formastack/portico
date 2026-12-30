#include <portico/window/a11y_prefs.h>
#ifdef PORTICO_WINDOW_HAVE_PORTAL_WATCH
#include "portal_settings.h"
#endif

PORTICO_WINDOW_API portico_window_a11y_prefs portico_window_a11y_prefs_query(void) {
    portico_window_a11y_prefs prefs = {.text_scale = 1.0f};
#ifdef PORTICO_WINDOW_HAVE_PORTAL_WATCH
    sd_bus *session = portal_settings_open();
    if (!session)
        return prefs;

    portal_value value;
    if (portal_settings_read(session, PORTAL_ANIMATIONS, &value))
        prefs.reduced_motion = !value.boolean;
    if (portal_settings_read(session, PORTAL_CONTRAST, &value))
        prefs.high_contrast = value.number == 1;
    else if (portal_settings_read(session, PORTAL_HIGH_CONTRAST, &value))
        prefs.high_contrast = value.boolean != 0;
    if (portal_settings_read(session, PORTAL_TEXT_SCALE, &value) && value.scale > 0.0 &&
        value.scale <= 10.0 && (float)value.scale > 0.0f)
        prefs.text_scale = (float)value.scale;
    sd_bus_unref(session);
#endif
    return prefs;
}
