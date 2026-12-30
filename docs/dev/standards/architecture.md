# Architecture

## Library graph

The Meson targets define the direct dependencies between Portico and Optics libraries.

| Target | Direct dependencies | Responsibility |
| :--- | :--- | :--- |
| [window](../../../libs/window/meson.build) | Native OS | Native handles, events, lifecycle, frame pacing and presentation coordination |
| [audio](../../../libs/audio/meson.build) | Native OS | PCM playback |
| [gamepad](../../../libs/gamepad/meson.build) | Native OS | Controller discovery and input |
| [render](../../../libs/render/meson.build) | window, optics-gfx | Optics device and surface references, frame packets, Canvas and offscreen targets |
| [ui](../../../libs/ui/meson.build) | optics-gfx, optics-text | Headless UI, layout, input, icons, motion and accessibility |
| [app](../../../libs/app/meson.build) | render, ui | Application shell implementing the window host over a UI context |

## Architectural rules

Apply the [platform boundary](../../adr/0002-renderer-independent-platform.md)
when placing a new capability.

- Keep `window`, `audio`, `gamepad` and the [root Cargo workspace](../../../Cargo.toml)
  usable without Optics. Let applications open each service independently.
  The Android host passes borrowed controller events to the input manager.
- Keep graphics dependencies behind the public Optics SDK in `render`
  and `ui`. The application shell combines those libraries. The host
  provides application directories and lifecycle events. The application
  owns persistence formats, migrations, navigation and background policy.
- Preserve the [one-way graph](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0166-one-way-library-graph-and-enforced-invariants.md).
  Only `app` connects `ui` to the window loop through `render`. Keep
  `window` and `ui` free of each other's headers. A new dependency edge
  requires an ADR.
- Follow [library naming](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0170-semantic-module-naming-and-optics-namespace.md).
  Each `libs/<mod>/` installs headers under `include/portico/`, exports
  `portico_<mod>_` symbols and publishes `portico-<mod>` crates.
- Keep the [core independent of asset formats and branded materials](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0174-pure-graphics-ui-core-retire-format-parsers-3d-and-materials.md).
  Callers decode documents and images before passing graphics primitives
  to the library.
- Review whether callers can already compose a proposed operation.
  Apply the [API design rules](api-design.md) to new interfaces. Remove
  superseded APIs in the same change without compatibility shims.
  Before 1.0 the SONAME includes the full version.
- Reserve standard output for applications and IPC. Send library
  diagnostics to standard error.

The [purity checker](../../../tools/check_library_purity.py) checks direct
Portico and Optics includes against the graph, including relative paths and transitive
public dependencies. It rejects relative paths into another library’s
private sources.
It also checks graphics API headers, retired library directories, branded
identifiers and library output. Review Meson dependencies and embedded
parsers separately. On Linux the [install plan test](../../../tests/project/test_install_plan.py)
also checks Meson’s shared library linker inputs against the allowed
transitive dependencies before the linker removes unused libraries.

## Window surface ownership

The window backend owns native objects and the order of protocol events.
It stops the presentation worker before detaching the native target.
The [presenter](../../../libs/window/include/portico/window/presentation.h)
owns its published frame data. The Optics adapter releases its graphics
surface before the window backend releases the native handles.

Route swapchain damage through the [gfx frame ledger](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0205-window-presenters-record-damage-in-the-gfx-ledger.md).
The [Wayland cursor backend](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0217-wayland-cursor-surface-damage.md)
owns its separate shared-memory surfaces. The purity check enforces the
call sites and private compositor tests verify the target objects.

Keep [configured window state](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0218-configured-window-frame-ownership.md)
in `window`. The application chooses control layout and hit testing from
the applied snapshot. A static platform capability cannot tell a host
who owns the current window frame.

## Context allocation

The [context helpers](../../../libs/ui/src/core/context_alloc.h) use public
device allocation calls. Free each allocation before its owning device.

## Steady-state UI allocation

A frame building the same widgets as the previous frame must make no
libc allocation or deallocation calls from `portico_ui_begin` through
`portico_ui_end`, regardless of input. Use the per-frame arena for
temporary storage. Structural changes, including node entry, removal
and store resizing, may use the persistent allocator. Snapshot publication
after `portico_ui_end` is outside this interval.

## Enforced invariants

Apply the [evidence policy](../../governance.md#evidence-and-invariants).
To claim a capability shipped, identify a reachable non-test caller.
To claim retirement, show removal across all callers. Cite the test or
experiment behind each measurement and state its limits.

Enforce system invariants through the compiler, build or deterministic
tests. Express local contracts through types, constants and focused
tests. Avoid global labels for local details. Revise or retire checks
with the behavior they protect.

| Contract | Enforcement |
| :--- | :--- |
| `[INV-ARCH-WLSLOT]` Wayland listeners cover every declared event | [Listener test](../../../libs/window/tests/wayland/test_wayland_listeners.py) |
| `[INV-ARCH-ARENA]` Steady-state UI frames avoid heap calls | [Allocator interception test](../../../libs/ui/tests/test_zero_alloc.c) |
