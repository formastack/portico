# Portico

**A cross-platform framework for native applications.**

Portico connects applications to the operating system. Use its C23
libraries and Rust bindings for native windows, events, input, audio and
controllers. Rust applications can also reuse directory discovery and
Android startup, transient state and controller forwarding. The primary
hosts are Wayland on Linux, Win32 on Windows and NativeActivity on Android.

## Choose an entry point

| Your application needs | Use | Graphics dependency |
| --- | --- | --- |
| A window and events for your own renderer | [`portico_window_run`](libs/window/include/portico/window/loop.h) | Your choice |
| PCM playback or controller polling, even without a window | [portico-audio](libs/audio/include/portico/audio.h) or [portico-gamepad](libs/gamepad/include/portico/gamepad.h) | None |
| Map a letterboxed framebuffer to window coordinates or accumulate captured mouse deltas | [portico-input](crates/portico-input/src/lib.rs) | None |
| Private storage paths or a Rust NativeActivity entry point | [portico-platform](docs/how-to/application-directories.md) or [portico-android](docs/how-to/run-on-android.md#start-a-rust-application) | None |
| A Canvas or custom passes in a native window | [`portico_render_run`](libs/render/include/portico/render.h) | optics-gfx |
| Widgets in an existing host | [portico-ui](libs/ui/include/portico/ui.h) | optics-gfx and optics-text |
| A window, renderer and widgets together | [`portico_app_run`](libs/app/include/portico/app.h) | portico-render and portico-ui |

[Optics](https://github.com/formastack/optics) is the sibling graphics SDK.
Portico owns the native window, event loop and frame schedule. Its optional
render adapter connects them to Optics, which owns GPU resources,
swapchains and submission. The application chooses navigation, data
formats, migrations and background behavior. See the
[architecture guide](docs/explanation/application-architecture.md).

## Build the platform libraries

Install the [native prerequisites](docs/dev/guides/setup.md). On Linux the
following profile requires Wayland for live windows and PipeWire for audio.

```sh
meson setup build-native -Drender=disabled -Daudio=enabled -Dgamepad=enabled -Dtests=true
meson test -C build-native
PORTICO_BUILD_DIR="$PWD/build-native" cargo test --workspace --locked
```

The root Cargo workspace and this Meson configuration work with a single
Portico checkout. Link individual packages with pkg-config, or use
`pkg-config --cflags --libs portico` and `<portico/portico.h>` for all
configured components. Use the
[Wayland client](libs/window/tests/wayland/test_native_window.c) as a
small example of submitting a native buffer without a GPU.

## Build with Optics

With the Linux [prerequisites](docs/dev/guides/setup.md) installed, clone
the two repositories into the same parent directory and build Optics first.

```sh
git clone https://github.com/formastack/portico.git
cd portico
git clone https://github.com/formastack/optics.git ../optics
git -C ../optics switch --detach "$(python3 tools/optics_revision.py --locked)"
meson setup ../optics/build ../optics
meson compile -C ../optics/build
meson setup build -Drender=enabled -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)" \
  -Dtests=true -Dexamples=true
meson compile -C build
meson test -C build
./build/examples/getting_started/hello_app
```

A matching installed Optics SDK also works. Omit `-Dpkg_config_path` when
pkg-config already finds the SDK. Use `-Dui=false` to build the adapter
without widgets. The [Rust graphics workspace](crates/Cargo.toml) uses
a pinned Optics Git revision. Use that same revision for the native SDK.
Portico 0.0.6 targets Optics 0.0.143. Rebuild older consumers with the
split SDK. For the checkouts above, test both workspaces from Portico.

```sh
export OPTICS_BUILD_DIR="$(realpath ../optics/build)"
export PORTICO_BUILD_DIR="$PWD/build"
export PKG_CONFIG_PATH="$OPTICS_BUILD_DIR/meson-uninstalled${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
cargo test --workspace --locked
cargo test --manifest-path crates/Cargo.toml --workspace --locked
```

See [Rust integration](docs/how-to/use-portico-from-rust.md) and
[Android](docs/how-to/run-on-android.md) for detailed setup.

## Local graphics development

From the primary checkout, create a linked worktree once. Build the shared
libraries there using the Meson commands above, with the sibling Optics
build in `../optics/build`.

```sh
git worktree add -b local ../portico-local main
cd ../portico-local
cd crates
mkdir -p .cargo
cp ../.cargo/graphics-local.toml .cargo/config.toml
cargo tree -p portico-app --prefix none | grep '^optics-'
```

Check that every Optics entry resolves to the sibling checkout. Cargo can
ignore a patch whose version fails the exact requirement. Run graphics
Cargo commands from `portico-local/crates/`. Keep the generated `crates/Cargo.lock`
changes local. Cargo reads the patch from the working directory hierarchy.
A command from the root with `--manifest-path` misses this override.

Before committing platform changes, review the files from the Portico root.
The root `Cargo.lock` tracks platform crates, including `portico-input`.
Cargo drops the Optics Git sources from `crates/Cargo.lock` when it
selects the local patch.

```sh
git ls-files --others --exclude-standard
git diff --cached --name-status
git diff --cached --exit-code -- crates/Cargo.lock
```

The last check fails if the graphics lockfile is staged. Commit graphics
dependency updates from the primary checkout, where
`python3 -B tools/optics_revision.py --locked` verifies the Git sources.
Follow the [release checks](docs/dev/guides/release.md) there.

## Migrate an existing client

Portico 0.0.1 changes the window and UI ABIs. Rebuild C and Rust dependents.
Use `portico_window_opts` for native attach, frame and detach. Observe
[pause and resume events](docs/reference/api.md#application-activity) in
`on_event`. Move Optics start, stop, record and prepare callbacks to
`portico_render_opts` and call `portico_render_run`. Window points and
rectangles now belong to Portico. Use `portico_render_headless_*` for pixel
readback. Existing UI applications can keep `portico_app_run`.

Remove `preview_rect` from `portico_ui_dnd_source_desc` initializers. Supply
`portico_window_ui_host.drop` to receive copied text at a position. Clipboard
paste callbacks no longer receive drops. Allow `PORTICO_UI_DND_ACTION_COPY`
on text targets. See [drag and drop](docs/reference/api.md#drag-and-drop).

Rust startup and recording callbacks expose
[borrowed handles](docs/explanation/rust-bindings.md#callback-lifetimes).
Helpers with explicit types should take `&mut portico_ui::UiContext<'_>`
or `&mut portico_app::RecordCommands<'_>` during these callbacks.

Rust Android clients can keep `portico_android::main!(run)` with
`AppDirs`. Add `portico-app` directly for the optional UI shell. Use
[`with_activity`](docs/how-to/run-on-android.md#start-a-rust-application)
to share the entry point's snapshot and controller callbacks.

For clients from before the repository split, move window, UI and app
headers and symbols to the Portico namespace. Keep graphics and text
under Optics. Replace the Android host class
with `org.portico.window.PorticoActivity` and add the matching
[Android library](docs/how-to/run-on-android.md) to the application. Rebuild from a clean build directory.

See [documentation](docs/index.md), [contributor guidance](docs/dev/index.md),
[governance](docs/governance.md) and the [MIT license](LICENSE).
