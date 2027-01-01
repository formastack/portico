# Rust bindings

The [platform workspace](../../Cargo.toml) builds on its own. The
[graphics workspace](../../crates/Cargo.toml) adds the Optics adapter,
UI and application bindings. Cargo resolves path dependencies before
selecting feature flags, so the workspaces keep separate lockfiles. C
clients use Meson directly.

## Choose a crate

Choose the layer that owns your entry point. A desktop application can
depend on `portico-app` alone, an existing renderer can embed `portico-ui`,
and code resolving storage paths can use `portico-platform` without loading
graphics or starting an event loop.

For a renderer you control, implement [`portico_window::Handler`](../../crates/portico-window/src/runner.rs)
and call `Window::run`. Use `attach` and `detach` to manage resources
associated with each native surface. `Handler::lifecycle` receives pause
and resume notifications. The [Android platform example](../../crates/portico-android/examples/platform_probe.rs)
uses those notifications to close and reopen its audio and controller
services. With `AppBuilder::on_event`, decode the same transitions with
`window::event::lifecycle`. The [Android entry point](../how-to/run-on-android.md#start-a-rust-application)
provides private directories and an optional borrowed Activity for transient
state and controller input.

### Event callbacks

`Handler::event`, `AppBuilder::on_event` and `HeadlessAppBuilder::on_event`
borrow a read-only `portico_window::Event`. Use the
[event accessors](../../crates/portico-window/src/event.rs) and return
`false` to consume a droppable event. The C ABI permits edits to ordinary input payloads.
Changes to lifecycle events are ignored. If a native control operation
synchronously dispatches another event during a Rust callback, the nested
event passes through without borrowing the active callback again.

### Callback lifetimes

The application owns the UI and the recording encoder. A helper called
from `StartHost::ui()` can take `&mut portico_ui::UiContext<'_>`. Keep
`portico_ui::Ui` for a context you create and own. A drawing helper called
with `RecordHost::encoder()` takes `&mut portico_app::RecordCommands<'_>`.
The host finishes recording when the callback returns. For an API that
requires an owned `gfx::Encoder`, record a child display list separately
and pass it to `draw_display_list`.

### Crate & Subsystem Mapping

| Crate | Responsibility | Re-exports | Native library |
| --- | --- | --- | --- |
| `portico-window` | Events, native window controls, input, pacing and host services | `sys` | `libportico_window` |
| `portico-audio` | Queued PCM playback | `sys` | `libportico_audio` |
| `portico-gamepad` | Controller state and connection changes | `sys` | `libportico_gamepad` |
| [`portico-input`](../../crates/portico-input/src/lib.rs) | Viewport mapping and relative motion | None | Pure Rust |
| `portico-render-sys` | Raw Optics presenter and readback bindings | Window and Optics types | `libportico_render` |
| `portico-ui` | Layout, widgets, semantics, immutable snapshots and motion | `gfx`, `sys` | `libportico_ui` |
| `portico-app` | Bind UI frames to the window host | `gfx`, `ui`, `window`, `sys` | `libportico_app` |
| `portico-platform` | Application directories | None | Pure Rust |
| `portico-android` | Android entry point and host integration | `window`, `AppDirs` on Android | NativeActivity glue |

## How the bindings share native types

Each native library has a raw `-sys` crate. Use `portico-app` for the safe
application and offscreen rendering interface. The standalone render
adapter currently exposes only raw bindings through `portico-render-sys`.
Bindgen reads the public headers and the raw bindings re-export upstream
opaque types. Sharing `optics-gfx-sys` prevents a device pointer in a
Portico callback from acquiring a separate Rust type. Use the wrapper's
`sys` export only where the caller can enforce the native lifetime and
threading requirements.

Native Portico bindings use `portico-build` to select a native package.
When building from source, each `-sys` crate configures Meson with
`-Dcomponent=<name>` and builds its own library in Cargo's output
directory. Cargo passes upstream pkg-config paths to the next build
script. The render adapter reuses the window library, and the application
reuses render and UI. A headless UI build needs only Optics graphics and
text. Window, audio and gamepad can each build independently.

Cargo tracks native sources and external SDK inputs. Each component
keeps a separate Meson build directory for each link mode, source tree,
toolchain configuration and dependency search path. On source changes,
Ninja updates just the affected targets. An unchanged build reuses the
generated package metadata and libraries.

The graphics bindings also use `optics-build` for native link ordering,
Windows DLL staging and library paths. Each project selects its own
source tree, Meson build or SDK prefix. A single
[link mode](../how-to/choose-a-static-or-shared-link.md) keeps all crates
on the same native graphics runtime.

## Verify each workspace

Follow the [Rust setup](../how-to/use-portico-from-rust.md), then run these
commands from the Portico repository. The platform checks work with a
single Portico checkout.

```sh
cargo test --locked --workspace
cargo test --locked --workspace --features static
cargo clippy --locked --workspace --all-targets -- -D warnings
cargo fmt --all --check
```

Cargo resolves Optics from the Git revision in the graphics manifest.
Use that revision for the native libraries too. Static linking requires
both sets of archives. For [local patches](../../README.md#local-graphics-development),
run inside `crates/` and omit `--manifest-path crates/Cargo.toml`.
The patch selects the sources and build directories. With both library
variants available, use `--features static` to exercise the archives.
Remove forced `OPTICS_DYNAMIC` and `PORTICO_DYNAMIC` settings from older
copies of the template before switching modes.

```sh
cargo test --manifest-path crates/Cargo.toml --workspace --locked
cargo test --manifest-path crates/Cargo.toml --workspace --locked --features static
cargo clippy --manifest-path crates/Cargo.toml --workspace --locked --all-targets -- -D warnings
cargo fmt --manifest-path crates/Cargo.toml --all --check
```

Android cross-compilation and on-device behaviour need
[separate checks](../how-to/run-on-android.md).
