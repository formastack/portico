---
id: ADR-0007
title: "Client caption regions and native window interaction"
status: draft
date: 2027-01-01
scope: [window, app, rust]
amends: []
superseded_by: null
negative_knowledge: false
---

# 0007. Client caption regions and native window interaction

- Status: Draft
- Date: 2027-01-01
- Decider: Pending
- Decision record: Pending

## Context and problem statement

A client-drawn header can include tabs, playback controls and an overlay.
The application knows the layout. The Win32 shell needs a synchronous
answer to a non-client hit test even between frames. Forwarding an ordinary
button press to application code cannot provide that answer on hover.

## Decision

Following [ADR-0002](0002-renderer-independent-platform.md#decision),
keep rendering and layout in the application and native hit testing in
the window backend. Expose a setter in C and Rust for the latest logical
drag rectangles and optional maximize control. Copy the rectangles before
returning. An empty set clears the targets.

On Win32, honor the existing client-decoration request and report the
configured owner. Resolve resize edges before the caption. Suppress resize
edges while maximized and all caption hits in fullscreen. Leave painting
and keyboard activation with the client. Win32 tracks the maximize button
press through capture and sends one system command on a matching release.
Other backends can ignore the geometry and keep their existing gesture paths.

## Alternatives and evidence

An application-specific window procedure would duplicate DPI and shell
integration in every host. A fixed title strip would steal pointer
input from arbitrary content. A callback into the layout tree would
add reentrancy to native message handling. Forwarding non-client clicks
to a frame-based input accumulator can lose the press position when a
non-client leave arrives in the same frame.

Use [geometry tests](../../libs/window/tests/test_win32_frame.c) for
hit precedence and [native tests](../../libs/window/tests/test_win32_geometry.c)
for real windows and synthetic DPI messages. Check shell flyouts and
mixed-monitor dragging on a desktop.

## Consequences

The C entry point adds a symbol. Applications using it need a matching
runtime library. Hosts must refresh regions after layout changes and
clear them while overlays obscure those controls. Native frames remain
the default.

## References

- [Window decorations](../how-to/window-decorations.md)
- [Windows Snap Layouts](https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/ui/apply-snap-layout-menu)
- [Decision process](../governance.md#decisions)
