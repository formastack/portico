---
id: ADR-0007
title: "Unified client caption regions and cross-platform window frame interaction"
status: accepted
date: 2027-01-02
scope: [window, app, rust]
amends: [ADR-0002]
superseded_by: null
negative_knowledge: true
---

# 0007. Unified client caption regions and cross-platform window frame interaction

- Status: Accepted
- Date: 2027-01-02
- Decider: Project maintainer
- Decision record: Accepted on 2027-01-02 after cross-platform audit of Portico and Wavora client-side decoration boundaries.

## Context and problem statement

A client-drawn header can include tabs, playback controls, search fields and
overlays. The application owns the layout and button painting, while the window
backend owns native window management gestures and shell integration.

Previously, `portico_window_set_caption_regions` was implemented only on Win32
while Wayland ignored it. Every cross-platform client-decorated application was
forced to maintain two divergent window-chrome implementations: publishing
declarative rectangles for Win32 non-client hit testing while simultaneously
reimplementing 8-edge resize borders, resize cursor tracking, double-click
maximize timing, titlebar drag initiation, and right-click system menu handling
in application `on_event` callbacks for Wayland.

## Decision

Amend [ADR-0002](0002-renderer-independent-platform.md#decision) to establish a
single, declarative, cross-platform client-frame contract:

1. **Shared pure caption geometry (`libs/window/src/frame/caption_frame.h`)**:
   - One pure, OS-independent geometry helper evaluates resize edges (respecting
     `fullscreen`, `maximized`, and per-edge `constrained` masks), optional
     maximize button target, and non-interactive `drag` rectangles.
   - `portico_window_set_caption_regions_opts` adds an optional logical
     `resize_border` width (`<= 0` uses the platform default: system frame
     metrics on Win32, `6.0` logical pixels on Wayland).
2. **Win32 backend**:
   - Honors `client_side_decorations` and answers `WM_NCHITTEST` synchronously
     from the shared caption geometry helper.
   - Resolves resize edges before maximize and drag targets, suppresses resize
     edges while maximized and all caption hits in fullscreen, and tracks
     `HTMAXBUTTON` clicks through capture to emit one `WM_SYSCOMMAND` while
     mirroring hover for Snap Layouts and client rollover.
3. **Wayland backend**:
   - Stores the published caption regions when `portico_window_set_caption_regions`
     is called (passing `nullptr` clears all regions and returns to manual
     client handling; passing an empty `drag` slice clears drag targets while
     keeping resize borders active for modal overlays).
   - While `decoration == PORTICO_WINDOW_DECORATION_CLIENT`, `!fullscreen`, and
     declarative caption handling is active:
     - Updates a dedicated frame-cursor layer in `libs/window/src/input/cursor.c`
       on pointer motion over resize edges so resize cursors take precedence
       over UI cursor hints without clobbering application cursor pins.
     - Intercepts primary pointer/touch presses on resize edges
       (`xdg_toplevel_resize`) and `drag` rectangles (single click ->
       `xdg_toplevel_move`, double-click within `400 ms` and `4.0` logical px
       when `can_maximize` -> toggle maximize/restore) before `on_event` and UI
       input folding.
     - Intercepts secondary presses on `drag` rectangles when
       `can_show_window_menu` -> `xdg_toplevel_show_window_menu`.
4. **Manual opt-out**:
   - Hosts that never call `portico_window_set_caption_regions` (or pass
     `nullptr`) retain full manual control through `on_event`,
     `portico_window_start_move`, `portico_window_start_resize`, and
     `portico_window_show_window_menu`.

## Alternatives and evidence

- *Keep Wayland CSD gestures in each application*: Rejected. Forces every CSD
  application to duplicate 300-600 lines of platform-coupled border hit testing,
  cursor tracking, double-click heuristics, and `on_event` interception while
  still publishing identical geometry to Win32.
- *Query the layout tree via callback during `WM_NCHITTEST`*: Rejected. Reentrant
  callbacks into immediate-mode UI state from Win32 message dispatch are unsafe.

Verified via pure cross-platform geometry tests
(`libs/window/tests/test_win32_frame.c`), Wayland toplevel/caption tests
(`libs/window/tests/wayland/test_wayland_toplevel.c`), and Win32 geometry tests
(`libs/window/tests/test_win32_geometry.c`).

## Consequences

- Cross-platform CSD applications publish caption rectangles once per build and
  render their window buttons; Portico owns native move, resize, edge cursors,
  double-click maximize, system menu, and Windows 11 Snap Layouts uniformly.
- `portico_window_set_caption_regions_opts` gains `float resize_border`
  (zero-initialized to platform default).

## References

- [ADR-0002](0002-renderer-independent-platform.md)
- [Window decorations](../how-to/window-decorations.md)
- [Windows Snap Layouts](https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/ui/apply-snap-layout-menu)
- [Decision process](../governance.md#decisions)
