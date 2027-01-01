# Use Portico from a Rust Project

For directories, native windows, audio, gamepads or the Android host,
use a single Portico checkout. The root workspace has no graphics
dependencies. For example, a client can use the window and audio crates
with its own renderer.

```toml
[dependencies]
portico-window = { path = "../portico/crates/portico-window" }
portico-audio = { path = "../portico/crates/portico-audio" }
```

Implement `portico_window::Handler` and pass it to `Window::run`.
[The platform example](../../crates/portico-android/examples/platform_probe.rs)
shows NativeActivity, audio lifecycle and controller forwarding.

If your host already delivers pointer events, you can use
[`portico-input`](../../crates/portico-input/src/lib.rs) alone. It needs
only Rust.

```toml
[dependencies]
portico-input = { path = "../portico/crates/portico-input" }
```

For a centered, letterboxed image, convert the rendered viewport to the
window units used by absolute pointer events.

```rust
use portico_input::Viewport;

let pixels = (1600, 1200);
let window = (800, 600);
let view = Viewport::fit(pixels, (960, 540)).in_window(window, pixels);
assert_eq!(view.normalized([400., 300.]), Some([0.5, 0.5]));
assert_eq!(view.normalized([400., 20.]), None); // Top letterbox bar.
```

Recompute the viewport after resizing or moving between displays. For
captured motion, feed device deltas directly to `RelativeMotion::push`
without applying window scale. Read `delta()` and reset the accumulator
after each sample, on capture changes and on focus loss.

For the UI application below, start in `projects/` with the Portico
source in `projects/portico/`. Cargo fetches the matching Optics crates
through `portico-app`.

## 1. Install the prerequisites

Install Rust 1.85 or newer, libclang for bindgen, pkg-config and the
[native build dependencies](../tutorials/01-getting-started.md). Set
`LIBCLANG_PATH` to libclang's directory if the build script cannot find it.
A Git checkout without bundled shaders requires `slangc`.

## 2. Build the native libraries

For a native build, skip ahead to [adding the dependency](#3-add-the-dependency).
Cargo builds only the Portico components in your dependency graph, using
the requested static or shared mode. For example, `portico-app` builds
window, render, UI and app once each. Add the audio or gamepad crates
separately if you need them.

For a manual Meson build, put an Optics checkout in `projects/optics/`.
Use `python3 tools/optics_revision.py` from Portico to identify the revision
pinned in [crates/Cargo.toml](../../crates/Cargo.toml).
From `projects/`, build Optics first so Meson can discover its packages.
Keep the default text configuration for UI applications.

```sh
meson setup optics/build optics
meson compile -C optics/build
export OPTICS_BUILD_DIR="$PWD/optics/build"
export PKG_CONFIG_PATH="$OPTICS_BUILD_DIR/meson-uninstalled${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
meson setup portico/build portico -Drender=enabled
meson compile -C portico/build
export PORTICO_BUILD_DIR="$PWD/portico/build"
```

## 3. Add the dependency

Run `cargo new hello` from `projects/`. In `hello/Cargo.toml`, add this line
under `[dependencies]`.

```toml
portico-app = { path = "../portico/crates/portico-app", features = ["static"] }
```

Use the re-exported `portico_app::{ui, window, gfx}` modules when working
with the application shell. This keeps one definition of each native
handle across the Rust interfaces. For a headless UI or standalone platform
directories, see the [crate table](../explanation/rust-bindings.md#crate--subsystem-mapping).

Replace `hello/src/main.rs` with the following application.

```rust
use portico_app::{Application, Config, RunError};

fn main() -> Result<(), RunError> {
    let mut count = 0;
    Application::run(Config::new("Counter")?, |frame, _| {
        frame.column().show(|frame| {
            if frame.button("Count") {
                count += 1;
            }
            frame.label(&format!("Clicks: {count}"));
        });
    })
}
```

## 4. Point the build at the libraries

The variables below select the two projects independently. Use absolute
paths. The build scripts require an exact version match for each component.
Keep all headers and libraries from the same revision of their project.

| Source | Optics | Portico |
| --- | --- | --- |
| Meson build | `OPTICS_BUILD_DIR` | `PORTICO_BUILD_DIR` |
| Prebuilt SDK prefix | `OPTICS_PREBUILT_DIR` | `PORTICO_PREBUILT_DIR` |
| Installed pkg-config packages | `OPTICS_USE_INSTALLED=1` | `PORTICO_USE_INSTALLED=1` |
| Explicit native source override | `OPTICS_SOURCE_DIR` | `PORTICO_SOURCE_DIR` |

For installed packages, add both pkg-config directories to
`PKG_CONFIG_PATH`. Cargo fetches the pinned Optics crates by default.
Cargo reads patches from the application workspace or its configuration,
so a patch in a Portico dependency checkout does not affect `hello/`.
For local co-development, copy the [patch table](../../.cargo/graphics-local.toml)
to `hello/.cargo/config.toml` and adjust its paths for the application.
Use one source identity for any direct Optics dependencies as well.
To disable Meson auto-build for both
projects, set `OPTICS_NO_AUTO_BUILD=1` and `PORTICO_NO_AUTO_BUILD=1`.
Standalone native packages build under Cargo's output directory.
For Cargo and Rust Analyzer to use the same builds,
set the variables in `hello/.cargo/config.toml` under `[env]`.

## 5. Make the shared libraries loadable

Skip this step for the static example above. To use
[shared libraries](choose-a-static-or-shared-link.md), remove the `static`
feature. For a development build on Linux or macOS, relay the runtime
library paths to your binary by adding this section to `hello/Cargo.toml`.

```toml
[build-dependencies]
portico-build = { path = "../portico/crates/portico-build" }
```

Use the same Portico checkout for both dependencies. Create `hello/build.rs`.

```rust
fn main() {
    portico_build::relay("APP_RS");
}
```

The relay includes the upstream Optics paths. On Windows, the build helper
stages DLLs next to the Cargo binaries. For deployment, package matching
shared libraries and configure the platform's loader search path.

## 6. Build and run

From `hello/`, run `cargo run` in a graphical session. Click **Count** and
check that the number increments.

For a display-free smoke test, run
`cargo test --manifest-path crates/Cargo.toml --locked -p portico-app --test headless_e2e headless_app_e2e_cpu`
from the primary `portico/` checkout. With a local patch, run in
`portico-local/crates/` and omit `--manifest-path crates/Cargo.toml`.
For a mobile entry point, see the
[Android guide](run-on-android.md) and the
[Rust NativeActivity example](../../crates/portico-app/examples/portico_mobile.rs).
