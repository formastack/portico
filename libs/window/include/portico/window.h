/*
 * window.h — umbrella header for libportico_window.
 *
 * Pulls in the cross-platform windowing loop, event/host seams, display
 * pacing, theme query, file dialog, drag-and-drop, and accessibility
 * transport. Per-platform backends are selected at build time (Wayland,
 * Win32, Android or Cocoa — ADR-0002) behind one public signature.
 *
 * Architecture and boundary decisions:
 *   - window is independent of any rendering engine or UI library
 *     (ADR-0002). Applications can supply frame callbacks directly or
 *     use a presenter with an optional input and accessibility host.
 *   - Theme query reads and watches the system color scheme (portal /
 *     libsystemd on Wayland, registry + WM_SETTINGCHANGE on Win32, KVO on
 *     Cocoa). File dialogs use xdg-desktop-portal, IFileOpen/SaveDialog,
 *     and NSOpen/SavePanel. Accessibility bridges expose the semantic tree
 *     via AT-SPI on Linux, UI Automation on Windows, and NSAccessibility on
 *     macOS.
 *   - See docs/ for the architecture, ADR, and reference documentation.
 */
#ifndef PORTICO_WINDOW_H
#define PORTICO_WINDOW_H

#include <portico/window/a11y.h>
#include <portico/window/a11y_prefs.h>
#include <portico/window/capability.h>
#include <portico/window/cursor.h>
#include <portico/window/dnd.h>
#include <portico/window/event.h>
#include <portico/window/file_dialog.h>
#include <portico/window/headless.h>
#include <portico/window/host.h>
#include <portico/window/loop.h>
#include <portico/window/state.h>
#include <portico/window/theme.h>

#endif /* PORTICO_WINDOW_H */
