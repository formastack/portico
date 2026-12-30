/* Expose just the Optics components required by this Portico build.
 * portico.pc advertises the components present in this SDK. */
#ifndef PORTICO_H
#define PORTICO_H

#include <optics/gfx.h>
#include <portico/window.h>

#define PORTICO_VERSION_MAJOR PORTICO_WINDOW_VERSION_MAJOR
#define PORTICO_VERSION_MINOR PORTICO_WINDOW_VERSION_MINOR
#define PORTICO_VERSION_PATCH PORTICO_WINDOW_VERSION_PATCH
#define PORTICO_VERSION_NUMBER PORTICO_WINDOW_VERSION_NUMBER

#ifdef PORTICO_HAVE_UI
#include <optics/text.h>
#include <portico/ui.h>
#endif
#ifdef PORTICO_HAVE_APP
#include <portico/app.h>
#endif

#endif /* PORTICO_H */
