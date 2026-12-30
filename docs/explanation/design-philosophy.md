# How Portico UI works

`portico-ui` is a widget toolkit that can run inside an existing host.
It accepts input as data, lays out widgets, tracks interaction and produces a
[scene snapshot](scene-snapshots.md). It uses Optics for text shaping,
measurement and drawing. A host can supply input directly or let
[`portico-app`](application-architecture.md#from-an-os-event-to-a-widget)
connect it to a native window.

## What a widget owns

In the [hello application](../../examples/getting_started/hello_app.c),
a button reports a click and the application increments its counter.
A similar button in a timer might start a session.

```c
portico_ui_response start = portico_ui_button(ui, &(portico_ui_button_opts){
    .label = "Start",
    .variant = PORTICO_UI_BUTTON_PRIMARY,
});
if (start.clicked)
    timer_start(timer);
```

The application declares the button each frame. UI uses a stable 64-bit
ID to associate it with retained state such as hover, focus and press
tracking. Changing the button variant changes its appearance while
preserving the interaction model. The timer owns its deadline, playback
policy and durable history. A timer can outlive the screen that started
it. See [ownership of view state](application-architecture.md#ownership-of-view-state).

The same split applies to accessibility. UI captures semantic roles,
names, state and bounds. Window handles communication with assistive
technology. App connects requests from that bridge to UI, so activating
a button through an assistive client can produce the same `clicked`
response as pointer input.

## How controls compose

Container and widget calls in [`<portico/ui.h>`](../../libs/ui/include/portico/ui.h)
answer different questions about a view. A scrollable list with a popup
menu uses all four operations below.

| Question | UI operation | Example |
| --- | --- | --- |
| What can the user see or change? | Widgets | A label describes an item, a checkbox edits a boolean and a button triggers an action. |
| Where does each item go? | Rows, columns and grids | A row aligns a label with its checkbox. A grid uses tracks and spans to position cards. |
| Which portion is visible? | `portico_ui_scroll_begin` | Scroll input changes the offset within a clipped viewport. An end anchor can keep a growing log at its last line. |
| What appears above the content? | `portico_ui_place_begin` | An anchored popup can extend beyond its parent. A tooltip can flip above its anchor near the display edge. |

Overlay bands order backdrops, chrome, popups, modals, tooltips and
notifications. Placement controls how the overlay fits the available
area. The same row, column and grid calls lay out its contents.

A custom control can wrap labels, icons and images in a
`portico_ui_pressable_begin` / `portico_ui_pressable_end` scope.
[`<portico/ui/patterns.h>`](../../libs/ui/include/portico/ui/patterns.h)
combines these primitives into tab strips, split panes, menus, trees and
other reusable interactions.

## Where layout ends and rendering begins

UI works in logical pixels. The host supplies the display scale, which
the snapshot captures for drawing. A separate accessibility text scale
changes font metrics and the resulting layout. On a high-density screen,
increasing display scale alone should leave the logical layout unchanged.

A label uses `optics-text` to shape and measure its contents. UI chooses
the label's placement, overflow policy and interaction bounds. Images
and viewports can incorporate an Optics image or display list created by
the application. The snapshot records the resulting visuals for a matching
Optics Canvas. The host controls when those visuals are presented.

The [motion helpers](../../libs/ui/include/portico/ui/motion.h) advance
caller-owned values by an explicit time step. The window loop supplies
timing and schedules frames. A headless host can advance the same
interaction with a deterministic sequence of inputs and time steps.
