# Scene snapshots and presentation

A widget tree changes as the application processes input. A presentation
worker needs a stable picture of one frame. `portico-ui` captures visuals,
interaction geometry, overlay ordering and accessibility strings in an
immutable snapshot. The snapshot retains its resources and can outlive
the UI context. Submitting it still requires an Optics Canvas compatible
with those resources.

## Who selects the active snapshot?

Creating a snapshot captures a generation. Submitting it records its
visuals into a Canvas session. Activating it selects the geometry and
semantics used for interaction. The [application shell](../../libs/app/src/app.c)
connects these operations to `portico-render`, so applications using
`portico_app_run` just declare their widgets in `build`.

The host determines when activation happens.

| Host | Activation point |
| --- | --- |
| [Threaded presenter](../../libs/render/src/render.c) | The window thread activates the snapshot when publishing the frame packet. A newer packet can supersede it before the worker claims it. |
| [Inline presenter](../../libs/render/src/render.c) | The adapter activates only after Optics reports successful presentation. Installing a `prepare` callback selects this path. |
| [Headless render session](../../libs/render/src/headless.c) | The host activates after a successful offscreen draw. |

With threaded presentation, interaction can advance ahead of the displayed
image. An active generation alone cannot confirm that a particular frame
reached the display.

## Embedding UI in a custom host

The following host keeps interaction aligned with successful presentation.
It builds on the UI thread, draws through Optics and activates the snapshot
only if the frame succeeds. A headless host can explicitly select the
snapshot whose geometry it wants to test.

```c
portico_ui_begin(ui, &input);
build_ui(ui);
portico_ui_end(ui);

portico_ui_scene_snapshot *snapshot = nullptr;
optics_gfx_result result = portico_ui_snapshot_create(ui, &snapshot);
if (result != OPTICS_GFX_OK)
    return result;

/* Application helper. Return the first drawing or presentation error. */
result = draw_and_present_snapshot(snapshot);
if (result == OPTICS_GFX_OK)
    result = portico_ui_snapshot_activate(ui, snapshot);
portico_ui_snapshot_release(snapshot);
return result;
```

The application's `draw_and_present_snapshot` helper calls
`portico_ui_snapshot_submit(snapshot, canvas)` inside an open Optics
Canvas session. It checks drawing, Canvas close, frame submission and
presentation. If any step fails, the caller releases the candidate and
keeps the previous interaction geometry active.

Activation validates the source UI identity and generation. An older generation
cannot replace a newer active generation. Removed or reincarnated nodes do not
inherit stale snapshot interaction state. Accessibility can be read from the
active UI snapshot with `portico_ui_accessibility_walk`, or directly from a retained
snapshot with `portico_ui_snapshot_accessibility_walk`.

Call `portico_ui_snapshot_create` only after `portico_ui_end`, without
concurrent UI mutation. A text or child recording failure leaves the
output empty. Propagate the error so the host never presents a partial tree.

In [Rust](../../crates/portico-ui/src/snapshot.rs), `Ui::snapshot()` returns
an owning `Snapshot`. This host submits it through its Canvas session and
calls `Ui::activate(&snapshot)` after successful
presentation. The raw Canvas submission method is unsafe because the caller
must uphold Canvas state, target exclusivity and device requirements.

## Drawing opacity

Frame-scoped node opacity (`portico_ui_set_opacity`) is modulated directly into each
node's compiled draw commands by scaling the straight sRGB alpha byte
([ADR-0109](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0109-premultiplied-command-opacity-scissor-bounded-layers-and-glyph-run-batching.md),
[ADR-0211](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0211-straight-srgb-color-contract-and-linear-premultiplication.md)),
so animated panel and HUD fades execute inside the single active Canvas pass
without spawning per-node offscreen render passes.
