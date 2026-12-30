# Rust Bindings

Portico owns a [Cargo workspace](../../Cargo.toml) and lockfile. Its Rust
bindings depend on the adjacent Optics workspace. The C libraries build
directly through Meson. A C-only consumer does not need Cargo.

## Direct Orthogonal Crates

Choose the layer that owns your entry point. A desktop application can
depend on `portico-app` alone, an existing renderer can embed `portico-ui`,
and code resolving storage paths can use `portico-platform` without loading
graphics or starting an event loop.

### Crate & Subsystem Mapping

| Crate | Responsibility | Re-exports | Native library |
| --- | --- | --- | --- |
| `portico-window` | Events, native window controls, input, pacing and host services | `sys` | `libportico_window` |
| `portico-ui` | Layout, widgets, semantics, immutable snapshots and motion | `gfx`, `sys` | `libportico_ui` |
| `portico-app` | Bind UI frames to the window host | `gfx`, `ui`, `window`, `sys` | `libportico_app` |
| `portico-platform` | Application directories | None | Pure Rust |
| `portico-android` | Android entry point and host integration | `app`, `AppDirs` on Android | NativeActivity glue |

## Workspace Structure

Each Portico C library has a raw `-sys` crate and a safe Rust wrapper.
Bindgen reads the public headers and the raw bindings re-export upstream
opaque types. Sharing `optics-gfx-sys` prevents a device pointer in a
Portico callback from acquiring a separate Rust type. Use the wrapper's
`sys` export only where the caller can enforce the native lifetime and
threading requirements.

The `optics-build` helper discovers the exact pkg-config packages, stages
Windows DLLs and passes library paths to dependents. Each project selects
its own source tree, Meson build or SDK prefix. A single
[link mode](../how-to/choose-a-static-or-shared-link.md) keeps all crates
on the same native graphics runtime.

## Development Linking & Testing

Follow the [Rust setup](../how-to/use-portico-from-rust.md), then run these
commands from the Portico repository.

```sh
cargo test --locked --workspace
cargo test --locked --workspace --features static
cargo clippy --locked --workspace --all-targets -- -D warnings
cargo fmt --all --check
```

The static suite requires both projects' archives. Android cross-compilation
and on-device behaviour need [separate checks](../how-to/run-on-android.md).
