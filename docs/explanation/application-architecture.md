# Application architecture

Portico is a cross-platform framework for native applications.
[Optics](https://github.com/formastack/optics) provides graphics infrastructure
for interactive software. A game can use Portico for controllers and audio
while keeping its own renderer. A document editor can use the same platform
services with Portico's window, widgets and Optics integration.

## Choose an entry point

| What you need | Start with | What your application supplies |
| --- | --- | --- |
| A native window with your renderer | [`portico_window_run`](../../libs/window/include/portico/window/loop.h) | Surface attachment, drawing, buffer commits and cleanup |
| Optics in a native window | [`portico_render_run`](../../libs/render/include/portico/render.h) | Canvas recording, custom passes or both |
| Widgets in an existing host | [`portico_ui_begin` and `portico_ui_end`](../../libs/ui/include/portico/ui.h) | Input, widget declarations and snapshot presentation |
| A window with a widget tree | [`portico_app_run`](../../libs/app/include/portico/app.h) | A UI build callback and application state |

The [C libraries](../../libs/meson.build) have these direct dependencies.
Each arrow points to a library the caller uses.

```text
portico-window  → native window system
portico-audio   → native audio output
portico-gamepad → native controller APIs

portico-render  → portico-window, optics-gfx
portico-ui      → optics-text, optics-gfx
portico-app     → portico-render, portico-ui
```

The first three libraries work independently of Optics and of each other.
Only the optional graphics packages need Optics. A UI context can run
without a native window. For tests, choose a [headless session](../reference/api.md#headless-sessions)
at the level you need. Window handles input and scheduling, render adds
pixel readback, and app connects the UI.

## Services have independent lifetimes

A timer can read settings before opening a window, play a bell without a
graphics device and save history after Android destroys a surface. Tying
all three operations to the first frame would make that impossible.

- [`portico-platform`](../how-to/application-directories.md) resolves private
  directories in Rust. On Android, [`portico-android`](../how-to/run-on-android.md#start-a-rust-application)
  passes owned paths to the application. The Activity can also carry a
  small, transient snapshot across recreation. The application chooses a file or
  database, schema, migration rules and save points. A user-selected document
  may require a separate, revocable permission.
- [`portico-audio`](../../libs/audio/include/portico/audio.h) queues PCM samples
  for the default output. The host decides what to play and when to suspend
  or reopen the stream.
- [`portico-gamepad`](../../libs/gamepad/include/portico/gamepad.h) reports
  connections, buttons and axes. The application maps them to actions and
  sets dead zones. On Android, the host [forwards controller input](../../crates/portico-android/examples/platform_probe.rs)
  before dispatching keyboard and touch events.

## Native windows and graphics surfaces

`portico-window` owns the native handles, event loop and frame pacing. The
Linux backend speaks Wayland exclusively. Windows uses Win32 and Android
uses NativeActivity. The existing Cocoa host follows the same interface.

A raw host borrows the native handles until `detach`. Each successful
`attach` has one matching `detach`. The `frame` callback receives current
pixel dimensions and commits a buffer on the window thread. For example,
the [Wayland client](../../libs/window/tests/wayland/test_native_window.c)
makes its surface visible by committing a shared-memory buffer. The client
leaves event dispatch and native handle destruction to Portico.

The optional [render adapter](../../libs/render/src/render.c) converts the
borrowed target into an Optics native surface descriptor. It holds the
device, graphics surface and Canvas references and asks `optics-gfx` to
acquire, submit and present frames. Optics manages the swapchain, command
buffers and GPU synchronization. Android can replace its native window
while the application and graphics device remain alive.

An engine that presents asynchronously can implement the
[presenter interface](../../libs/window/include/portico/window/presentation.h)
in place of the raw callbacks. The window loop supplies a ticket containing
the size and configuration that belong together. A newer ticket can replace
an unclaimed one. On Wayland the window backend brackets the actual
buffer commit with the matching geometry and configure acknowledgement.
The window loop joins its presentation worker before detach.

## From an OS event to a widget

1. `portico-window` translates native input into ordered
   [`portico_window_event`](../../libs/window/include/portico/window/event.h)
   values. The optional `on_event` callback can rewrite or consume input
   before it reaches the frame. Close, resize, scale, focus, resume and
   pause are observe-only notifications.
2. Window folds accepted input into `portico_window_input`. The raw
   renderer can read it directly.
3. For a widget application, [`portico-app`](../../libs/app/src/app.c)
   converts that snapshot to `portico_ui_input` and calls the application's
   `build` function inside a UI frame.
4. [`portico-ui`](design-philosophy.md) resolves layout, interaction and
   accessibility semantics. App passes requests such as cursor changes
   back to window, which talks to the OS. App supplies the
   [snapshot callbacks](scene-snapshots.md) used by render.

For example, Wayland can send wheel steps before the matching axis event.
Window uses those steps once on that axis. Without them it estimates one
notch per ten surface units. Finger and continuous scrolling use logical
pixels. The host can change the direction or channel before accumulation.
UI then decides which scroll area handles the gesture.

[Pause and resume](../reference/api.md#application-activity) describe
application activity. A resume can precede the first surface. Use surface
attachment for drawing resources and activity notifications for decisions
such as suspending playback.

## Combining a custom pass with a HUD

An application can render a scene through Optics and draw UI over it
in the same frame. With `portico_app_run`, the ownership split determines
which callback to use.

| Callback or field | Role |
| --- | --- |
| `build` | Declare widgets and their interaction state. |
| `prepare` | Record custom graphics or compute work on the acquired frame before the Canvas pass. End any pass you open. |
| `no_clear = true` | Preserve the image drawn by `prepare` when Canvas begins. |
| `record` | Record a display list that render replays below the UI snapshot. |

The [shader example](../../examples/getting_started/shader_window.c)
draws directly into the frame in `prepare`. The
[Canvas example](../../examples/getting_started/canvas_window.c) records
a display list. With `prepare` installed, render runs inline and calls
`record` after preparation so the recorder can use its results. Otherwise
the adapter can publish immutable display lists and snapshots to the
presentation worker.

Leave frame submission and presentation to the adapter. Applications
that own the entire graphics loop can instead follow the Optics guide to
[recording and presenting a frame](https://github.com/formastack/optics/blob/main/docs/how-to/record-and-present-a-frame.md),
including depth attachments and surface recovery.

## Ownership of view state

When a screen disappears, its widgets, model and shared resources can
have different lifetimes.

| State | Examples | Owner | Release point |
| --- | --- | --- | --- |
| Widget state | Hover, scroll offset, text-edit buffer, focus | UI, per node | After eight absent frames of grace, or on context release |
| Screen model | Loaded data, in-flight work, per-page images | Application, per route | When the route leaves navigation history |
| Shared resources | Glyph atlas, icon masks, decoded images | Respective caches | On eviction or cache teardown |

A custom widget can attach a release function to `portico_ui_node_state`.
UI calls it before freeing that state, whether the node expires or the
context is released. Keep resources the destructor uses alive through
context teardown.

A [navigation scope](../../libs/ui/include/portico/ui/patterns.h) reports
two different facts. `out_changed` tells the application when to cancel
work for a screen it just left. That screen may still be in the back
history. After `portico_ui_nav_end`, `out_reachable` lists the current
route and all back and forward entries. Checking the full set every frame
also covers redirects during the frame a model was created.

```c
const uint32_t shown = app->route; /* the route on screen last frame */
bool changed = false;
portico_ui_nav_reachable reachable = {};
if (portico_ui_nav_begin(ui, &(portico_ui_nav_opts){
                                .route_count = PAGE_COUNT,
                                .route = &app->route,
                                .out_changed = &changed,
                                .out_reachable = &reachable,
                            })) {
    build_page(ui, app->route, page_model_get_or_create(app, app->route)); /* lazy */
    portico_ui_nav_end(ui);

    if (changed && shown != app->route)
        page_model_cancel_work(app, shown); /* off screen, maybe still in history */

    /* Reconcile only when the scope opened: the report is written by nav_end. */
    for (uint32_t r = 0; r < PAGE_COUNT; r++) {
        bool keep = false;
        for (uint32_t i = 0; i < reachable.count; i++)
            keep |= reachable.routes[i] == r;
        if (!keep)
            page_model_dispose(app, r); /* no-op when route r holds nothing */
    }
}
```

When the application stops building a navigation scope, it releases that
scope's models itself. There is no later `nav_end` to report them.

## Related decisions

- [Portico as a sibling native application framework](../adr/0001-native-application-framework.md)
- [Renderer-independent native services and presentation](../adr/0002-renderer-independent-platform.md)
- [Widget state destructors and reachable routes](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0198-retained-state-destructors-and-reachable-routes.md)
