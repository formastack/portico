# Portico

**A cross-platform framework for native applications.**

Portico provides a native window loop, a headless UI toolkit and an application
shell. It uses the public [Optics](https://github.com/ming2k/optics) graphics
and text SDK. Each project has its own Meson build and Cargo workspace.

## Build from sibling checkouts

With the Linux [prerequisites](docs/dev/guides/setup.md) installed, clone
the two repositories into the same parent directory and build Optics first.

```sh
git clone https://github.com/ming2k/optics.git
git clone https://github.com/ming2k/portico.git
cd portico
meson setup ../optics/build ../optics
meson compile -C ../optics/build
meson setup build -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)" \
  -Dtests=true -Dexamples=true
meson compile -C build
meson test -C build
./build/examples/getting_started/hello_app
```

A matching installed Optics SDK also works. Omit `-Dpkg_config_path` when
pkg-config already finds the SDK. Use `-Dui=false` to build just the
window library. See [Rust integration](docs/how-to/use-portico-from-rust.md)
and [Android](docs/how-to/run-on-android.md) for other hosts.

## Choose an entry point

| Package | Owns | Dependencies |
| --- | --- | --- |
| [portico-window](libs/window/include/portico/window.h) | Wayland, Win32, Cocoa and Android hosts, event delivery, input, pacing and presentation coordination | optics-gfx |
| [portico-ui](libs/ui/include/portico/ui.h) | Widgets, layout, interaction, semantics and immutable snapshots | optics-gfx, optics-text |
| [portico-app](libs/app/include/portico/app.h) | Binds a UI context to the window host | portico-window, portico-ui |
| [portico-platform](crates/portico-platform/src/lib.rs) | Application data, preference and cache locations | Rust standard library |
| [portico-android](crates/portico-android/src/lib.rs) | Rust NativeActivity entry and private directory handoff | portico-app, portico-platform on Android |

For C use `<portico/portico.h>` with `pkg-config --cflags --libs portico`.
The three C libraries have safe Rust crates and corresponding `-sys` crates.
Applications own their data models, persistence formats, navigation and
background policy. Resolving directories requires no UI or GPU context.

## Migrate an existing client

Change `optics_{window,ui,app}_*` to `portico_{window,ui,app}_*` and the
corresponding uppercase macros, header paths, library and Cargo names.
Keep graphics and text types under `optics`. Replace the Android host class
with `org.portico.window.PorticoActivity` and add the matching
[Android library](docs/how-to/run-on-android.md) to the application. Rebuild from a clean build directory.

See [documentation](docs/index.md), [contributor guidance](docs/dev/index.md),
[governance](docs/governance.md) and the [MIT license](LICENSE).
