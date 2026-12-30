/*
 * window.h — umbrella header for libportico_window.
 *
 * Pulls in the cross-platform windowing loop, event/host seams, display
 * pacing, theme query, file dialog, drag-and-drop, and accessibility
 * transport. Per-platform backends are selected at build time (Wayland,
 * Win32, or Cocoa — ADR-0044/0056/0202) behind one public signature.
 *
 * Architecture and boundary decisions:
 *   - window depends only on gfx and must never include a UI header
 *     (ADR-0166). It drives any consumer through the portico_window_ui_host
 *     seam (<portico/window/host.h>), which libportico_app implements over
 *     libportico_ui (ADR-0172).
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
