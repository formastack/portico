/* Static feature discovery. Meson selects one native backend (ADR-0044).
 * Desktop services can also depend on separately linked transports. */
#include <portico/window/capability.h>

#include "a11y/a11y_internal.h" /* portico_window_a11y_bridge_present (ADR-0191) */

/* ------------------------------------------------------------------ */
/*  Backend identity                                                  */
/* ------------------------------------------------------------------ */

#if defined(PORTICO_WINDOW_BACKEND_WAYLAND)
#define PORTICO_WINDOW_BACKEND_NAME "wayland"
#elif defined(PORTICO_WINDOW_BACKEND_WIN32)
#define PORTICO_WINDOW_BACKEND_NAME "win32"
#elif defined(PORTICO_WINDOW_BACKEND_COCOA)
#define PORTICO_WINDOW_BACKEND_NAME "cocoa"
#elif defined(PORTICO_WINDOW_BACKEND_ANDROID)
#define PORTICO_WINDOW_BACKEND_NAME "android"
#else
#define PORTICO_WINDOW_BACKEND_NAME "none"
#endif

const char *portico_window_backend_name(void) {
    return PORTICO_WINDOW_BACKEND_NAME;
}

bool portico_window_supports(portico_window_capability cap) {
#if defined(PORTICO_WINDOW_BACKEND_WAYLAND)
    constexpr bool wayland = true;
#else
    constexpr bool wayland = false;
#endif
#if defined(PORTICO_WINDOW_BACKEND_WIN32)
    constexpr bool win32 = true;
#else
    constexpr bool win32 = false;
#endif
#if defined(PORTICO_WINDOW_BACKEND_COCOA)
    constexpr bool cocoa = true;
#else
    constexpr bool cocoa = false;
#endif
#if defined(PORTICO_WINDOW_HAVE_PORTAL_WATCH)
    constexpr bool portal = true;
#else
    constexpr bool portal = false;
#endif

#if defined(PORTICO_WINDOW_BACKEND_ANDROID)
    constexpr bool android = true;
#else
    constexpr bool android = false;
#endif

    switch (cap) {
    case PORTICO_WINDOW_CAP_CLIPBOARD:
        return wayland || win32 || cocoa || android;
    case PORTICO_WINDOW_CAP_WINDOW_CONTROL:
    case PORTICO_WINDOW_CAP_DROP_TARGET:
    case PORTICO_WINDOW_CAP_DRAG_SOURCE:
        return wayland || win32 || cocoa;
    case PORTICO_WINDOW_CAP_FILE_DIALOG:
    case PORTICO_WINDOW_CAP_THEME_WATCH:
        return (wayland && portal) || win32 || cocoa;
    case PORTICO_WINDOW_CAP_A11Y:
        return portico_window_a11y_bridge_present;
    case PORTICO_WINDOW_CAP_PRIMARY_SELECTION:
    case PORTICO_WINDOW_CAP_TABLET:
    case PORTICO_WINDOW_CAP_ACTIVATION_TOKEN:
        return wayland;
    case PORTICO_WINDOW_CAP_DECORATIONS:
        /* Wayland negotiates this per window. See portico_window_get_state. */
        return win32 || cocoa;
    case PORTICO_WINDOW_CAP_FRACTIONAL_SCALE:
        return wayland || win32 || android;
    }
    return false; /* Unknown values from a newer caller. */
}
