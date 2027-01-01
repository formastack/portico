# Setup

## Prerequisites

Use a C23 compiler that supports `#embed` for the complete development
build. On Linux, use Clang 19 or newer or GCC 15 or newer. Install Meson
1.8+, Ninja, pkg-config and Python 3.11+. The optional C++ public-header
check needs a C++23 compiler.

| Area | Linux dependencies |
| --- | --- |
| Optics graphics from source | Vulkan 1.3 headers and loader, Slang (`slangc`), SPIR-V Tools |
| Optics text | Fontconfig, FreeType, HarfBuzz and FriBidi development files |
| PCM playback | PipeWire development files (0.3.50 or newer) |
| Native windows | Wayland client and cursor libraries, Wayland scanner and protocols with cursor-shape-v1, xkbcommon |
| Desktop integration | libsystemd for portals and AT-SPI, `dbus-run-session` for private-bus tests |
| Graphics tests | Vulkan development files and Slang for the example shader fixture, a Vulkan driver for GPU tests, Wayland server development files for protocol tests |
| Rust | Rust 1.85+ and libclang for bindgen |

Use [the platform guide](../cross-platform.md) for target-specific behaviour.
The [Android guide](../../how-to/run-on-android.md) documents its NDK,
Java and packaging toolchain.

## Configure

The standalone build has no GPU, text or Optics source requirement.

```sh
meson setup build-native -Drender=disabled -Dtests=true
meson test -C build-native
```

Use `-Daudio=enabled` or `-Dgamepad=enabled` to require a service.
Automatic detection omits unsupported services. A Linux build without
Wayland development files only supports the headless window API.

### Graphics and UI

Keep matching `optics/` and `portico/` checkouts in the same parent
directory. Run commands from the Portico root. Configure and build Optics
before asking Meson to resolve Portico's dependencies.

```sh
meson setup ../optics/build ../optics
meson compile -C ../optics/build
meson setup build -Drender=enabled -Dtests=true -Dexamples=true \
  -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)"
```

An installed Optics SDK can supply the same C packages. Select its
pkg-config directory in place of `meson-uninstalled`, or omit the path
when pkg-config finds it by default. The exact Optics version in
[meson.build](../../../meson.build) must agree with the dependency pins in
[crates/Cargo.toml](../../../crates/Cargo.toml). Run
`python3 tools/optics_revision.py --locked` in a clean checkout to print
the exact commit used for both CI and Cargo. A sibling source tree is
only needed for the source commands above or for local Cargo patches.

The default configuration builds shared and static libraries. Use
`-Dui=false` in Portico for a canvas configuration. Optics can also
be built with `-Dtext=false` in this case.
Enable `-Ddevtools=enabled`
when debugging UI interactions in a build without debug information.

## Build

```sh
meson compile -C build
meson test -C build --print-errorlogs
```

A headless run covers the default suites. On a desktop with a native
window backend, run `./build/examples/getting_started/hello_app` to check
that the shell displays its UI. See [local development](local-dev.md)
and [testing](testing.md) for focused commands.

## Build Directory Conventions & Hygiene

Keep the two build trees separate. Cargo discovers `build/` under each
project automatically. Use distinct directories for alternate compilers,
sanitizers and target architectures. Keep reports under the relevant build
tree. Changing the native SDK location may require a fresh configuration
because Meson caches dependency resolution.

## Editor Setup

Point clangd at Portico's `build/compile_commands.json`. Configure Rust
Analyzer with the Portico workspace manifest. For non-default directories
use [the Rust environment variables](../../how-to/use-portico-from-rust.md#4-point-the-build-at-the-libraries).

## Formatting

Use the repository's [.editorconfig](../../../.editorconfig) and
[.clang-format](../../../.clang-format). Match the formatter version pinned
in the [Checks workflow](../../../.github/workflows/checks.yml). Run the tracked
source check from the Portico root in Bash with GNU xargs.

```bash
set -o pipefail
git ls-files -z -- '*.c' '*.h' '*.m' '*.cpp' |
  xargs -0 -r clang-format --dry-run --Werror --
cargo fmt --all --check
cargo fmt --manifest-path crates/Cargo.toml --all --check
```

Check untracked sources explicitly before staging.

```bash
git ls-files --others --exclude-standard -z -- '*.c' '*.h' '*.m' '*.cpp' |
  xargs -0 -r clang-format --dry-run --Werror --
```

## Troubleshooting

| Symptom | First check |
| --- | --- |
| Graphics build cannot find Optics | Inspect the package version and pkg-config path in `build/meson-logs/meson-log.txt`. |
| Backend reports `none` on Linux | Install Wayland and keyboard dependencies, then configure a fresh directory. |
| Missing `slangc` for graphics tests | Install Slang even if the Optics libraries came from a precompiled SDK. |
| Cargo selects different libraries | Pin both build paths and inspect the [link mode](../../how-to/choose-a-static-or-shared-link.md). |
