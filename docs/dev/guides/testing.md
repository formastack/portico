# Testing

## Scope

Configure with `-Dtests=true` using [setup](setup.md#configure). Portico
tests native event delivery, audio queues and controller input with
`-Drender=disabled`. The graphics profile also tests UI state, frame
composition and the public application shell. Run the Optics test suite in its own checkout for
renderer, shader, image, text or device changes.

The [Android tooling suite](../../../tools/android/optics_lab.py) runs
standalone packaging tests when the sibling Optics checkout is absent.
For the full device qualification suite, use the matching Optics checkout
or set `PORTICO_OPTICS_SOURCE` to its location.

## Layer Contract

| Suite | Checks | Typical targets |
| --- | --- | --- |
| `unit` | Deterministic logic and internal contracts | `test_event`, `test_host_binding`, `test_zero_alloc` |
| `integration` | Device, system-service or library boundaries | `present_damage`, `ui_gpu_render`, `gpu_stack` |
| `e2e` | Application-visible scenarios against public APIs | `public_frame`, `ui_steady_damage`, `app_driver` |
| `lint` | Source, layout, installation and version contracts | `header_install_plan`, `library_purity`, `version_lockstep_tree` |
| `tooling` | Tool self-tests | `doc_links_selftest`, `android_tooling` |

### Window surface ownership

Test startup, frame production, failure and teardown. For a surface
replacement, check the last use of the old surface and the first present
on the new one. Run `window_headless_lifecycle` and `present_damage` first.
A headless run cannot establish how a compositor or Activity handles
native surface destruction.

### Headless Semantic Automation (C23 & Rust)

Use the [C UI driver](../../../libs/app/tests/ui_driver.h) for public
application scenarios and the [Rust headless tests](../../../crates/portico-app/tests/headless_e2e.rs)
for the equivalent binding path. Prefer role, label and value assertions
for interaction. Use pixel checks when colour, clipping, composition or
glyph placement is part of the contract. Exercise the CPU case before
investigating a failing GPU scenario.

## One Harness, One Fixture Layer

Use the shared [assertion harness](../../../tests/support/optics_test.h)
for CPU tests. Reserve the [device fixture](../../../tests/support/gfx_test.h)
for tests needing a native device. Keep internal helpers local to the
library under test. A public consumer should build without including any
private Optics or Portico header.

## Topology and Registration

Tests in `libs/<module>/tests` exercise the owning library. Cross-library
contracts live under [tests/portico](../../../tests/portico/meson.build).
[Project checks](../../../tests/project/meson.build) run after all selected
libraries and test targets are registered.

### Leak coverage

Register lifecycle probes in `lifecycle_tests` next to the executable
definition. Run `meson test -C build leak_coverage window_headless_lifecycle`
and inspect both the lifecycle output and sanitizer diagnostics. The
[allocation test](../../../libs/ui/tests/test_zero_alloc.c) counts calls
inside a warmed UI frame on glibc without ASan. Run this in a regular
build as well as checking ownership under sanitizers.

## Running Tests

```sh
meson test -C build --list
meson test -C build --print-errorlogs
meson test -C build --suite unit
meson test -C build --suite e2e
meson test -C build --suite integration --print-errorlogs
```

The default test setup excludes `bench`, `fuzz` and `conformance`. Meson
rebuilds selected targets automatically. Inspect `build/meson-logs/testlog.txt`
for the command, environment and any skipped tests.

On Linux, the playback and output-removal tests use private D-Bus,
PipeWire and WirePlumber sessions with a virtual sink. Install WirePlumber
0.5 or newer, `wpctl`, `dbus-run-session`, `pipewire`, `pw-cli` and
`pw-dump` before configuring the build. Check for `audio_pipewire` and
`audio_sink_removal` in the integration suite. Meson omits these tests when
the tools are missing. The Ubuntu 26.04 CI jobs require both tests.
The fixture waits for the private sink to become the default output and
checks both daemons' exit codes directly. On a server disconnect, WirePlumber must
observe the disconnect and exit. During sink removal both services must
stay up. A service crash fails the run even when the client succeeds.

### Documentation checks

```sh
meson test -C build adrs adrs_selftest doc_links doc_links_selftest
python3 -B tools/gen_symbols.py --check
```

### Cross-platform verification

On a GPU-equipped host, require a device rather than accepting a missing
fixture. To inspect each failure independently, serialize integration tests.

```sh
OPTICS_TEST_REQUIRE_GPU=1 meson test -C build --suite integration -j 1 --print-errorlogs
```

For Vulkan validation, install the validation layer and set
`OPTICS_TEST_REQUIRE_VALIDATION=1`. To explicitly permit software rendering
use `OPTICS_GFX_ALLOW_SOFTWARE_DEVICE=1`. Record the selected device.
For a configured native window backend and active graphical session,
run the opt-in compositor tests.

```sh
OPTICS_TEST_REQUIRE_CONFORMS=1 meson test -C build --suite conformance --print-errorlogs
```

On Linux, [the Wayland runner](../../../tools/ci/wayland.py) can use a
private Sway compositor and Lavapipe. With those installed, run
`python3 -B tools/ci/wayland.py conformance build` as an unprivileged user.
Use `meson test -C build wayland_listeners` to check the protocol listener
coverage without launching a compositor. If the protocol changes, review
the output of `meson compile -C build update-wayland-listeners` when that
target is available. The [platform guide](../cross-platform.md#support-tiers)
distinguishes native build, rendering and conformance evidence.

Run `meson test -C build wayland_ime` with wayland-server installed to
check session boundaries, selection updates, late replies and the 4,000-byte
surrounding-text limit on a private protocol connection. For deployment,
test the target compositor and input method together. Compose and commit
in a long multilingual document. Change only the selection anchor, then
move between two fields during composition. Verify that the new field
receives only its own text. Check cancellation, undo and focus recovery.
Record the input method and engine versions alongside the results.

For a physical Vulkan device, pass the driver's manifest and select a
compatible renderer for the private compositor. For example, on a system
with an Intel ICD and a working EGL render node, run

```sh
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/intel_icd.x86_64.json \
  WLR_RENDERER=gles2 VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation \
  python3 -B tools/ci/wayland.py conformance build
```

Check the device name in `build/meson-logs/testlog.txt`. The default Pixman
compositor can pass the shared-memory test while the selected Vulkan driver
fails to create a presentation surface. Record both the renderer and driver.
The private compositor has a virtual output. For display timing, follow
[hardware qualification](release.md#wayland-hardware-qualification).

#### Windows verification

In an MSYS2 CLANG64 or UCRT64 shell, build the two checkouts as in
[Windows CI](../../../.github/workflows/ci-cross.yml). Put the Optics
graphics and text DLL directories on `PATH`. Exercise Win32 input and
pixel capture with the D3D12 software adapter first.

```sh
bash tools/ci/check-installed-prefix.sh build ../optics/build
OPTICS_GFX_D3D12_WARP=1 OPTICS_TEST_REQUIRE_GPU=1 OPTICS_TEST_REQUIRE_CONFORMS=1 \
  meson test -C build --no-rebuild -j 1 --print-errorlogs --suite integration --suite conformance
```

Run the native services independently with `-Drender=disabled` as well.
These checks need an interactive Windows session. The synthetic input
messages target windows created by the tests.

```sh
OPTICS_TEST_REQUIRE_CONFORMS=1 meson test -C build -j 1 --print-errorlogs \
  native_win32 win32_input win32_geometry win32_presenter \
  gamepad_xinput audio_wasapi_stream
```

The window tests cover nested loops, COM ownership, pointer capture,
focus loss, UTF-16 input, DPI notifications with and without a size change,
and shutdown during a synchronous message from the presentation thread.
The simulated services exercise XInput reconnects and failed samples,
WASAPI startup failures and device loss during playback.

Repeat `window_conformance` in the graphics build with
`OPTICS_GFX_D3D12_WARP` unset on the intended GPU. Record adapter, driver
and display scales. Check composition with a real IME, mixed-DPI monitor
transitions, minimize and restore, and shutdown during active playback.
Compatibility layers and synthetic messages provide separate evidence.

For physical device checks, connect an XInput controller and select a
working default WASAPI endpoint. Require both cases to run.

```sh
OPTICS_TEST_REQUIRE_ALL=1 meson test -C build -j 1 --print-errorlogs \
  gamepad_xinput_device audio_wasapi
```

The controller check matches the actual device list. The audio test opens
the endpoint twice and checks that queued silent samples drain each time.

#### Android verification

```sh
meson test -C build test_android_recovery test_android_services android_tooling
```

These are desktop checks. For packaged Activities, Java integration and
process restart, use [Android qualification](android-qualification.md).

#### macOS verification status

[ci-macos](../../../.github/workflows/ci-macos.yml) runs only by manual
dispatch. Obtain the repository owner's explicit permission for each run
as required by `AGENTS.md`, then select the revision and confirm
`owner_approved` (off by default). Retries require a new dispatch.
Pushes, pull requests and tags never schedule a macOS runner.

The macOS 26 arm64 job builds the locked Optics revision and Portico,
checks Cocoa linkage and runs headless suites. Record both revisions
and the workflow run when reporting a result. Record evidence for Metal
presentation, input and VoiceOver separately on real hardware.
See [Metal 4 status](release.md#metal-4-status).

### Compare performance baselines

On a Vulkan desktop with text enabled, build a baseline report and
compare a candidate under equivalent conditions. Use a different output
path for the candidate.

```sh
meson test -C build bench_suite_selftest
OPTICS_PERF_REPORT_JSON="$PWD/build/baseline.json" \
  meson test -C build --suite bench -v bench_suite
OPTICS_PERF_BASELINE="$PWD/build/baseline.json" \
  OPTICS_PERF_REPORT_JSON="$PWD/build/candidate.json" \
  meson test -C build --suite bench -v bench_suite
```

Check hardware identity and scenario coverage before interpreting timing
changes. See [performance verification](../standards/performance.md).

## Interpret Failures

Reproduce a failing case by name, for example
`meson test -C build -v test_clock`. Check the selected backend and
configuration before diagnosing missing tests. A skipped scenario needs
its runtime prerequisites before it can support a behavioural claim.

## Sanitizers

Use distinct builds of both projects. The following example follows the
Linux address and undefined behaviour sanitizer configuration.

```sh
meson setup ../optics/build-asan ../optics --buildtype=debugoptimized \
  -Db_sanitize=address,undefined -Db_lundef=false
meson compile -C ../optics/build-asan
meson setup build-asan --buildtype=debugoptimized -Dtests=true \
  -Dpkg_config_path="$(realpath ../optics/build-asan/meson-uninstalled)" \
  -Db_sanitize=address,undefined -Db_lundef=false
meson test -C build-asan --print-errorlogs
```

The root build applies the sanitizer environment and increases timeouts.
Keep the first failing trace and a reproducible input.

## Rust Workspace

After compiling both native projects, run these from Portico.

```sh
export OPTICS_BUILD_DIR="$(realpath ../optics/build)"
export PORTICO_BUILD_DIR="$(realpath build)"
export PKG_CONFIG_PATH="$OPTICS_BUILD_DIR/meson-uninstalled${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
cargo fmt --all --check
cargo clippy --workspace --all-targets --locked -- -D warnings
RUSTDOCFLAGS="-D warnings" cargo doc --workspace --locked --no-deps
cargo test --workspace --locked
OPTICS_STATIC=1 cargo test --workspace --locked
cargo fmt --manifest-path crates/Cargo.toml --all --check
cargo clippy --manifest-path crates/Cargo.toml --workspace --all-targets --locked -- -D warnings
RUSTDOCFLAGS="-D warnings" cargo doc --manifest-path crates/Cargo.toml --workspace --locked --no-deps
cargo test --manifest-path crates/Cargo.toml --workspace --locked
OPTICS_STATIC=1 cargo test --manifest-path crates/Cargo.toml --workspace --locked
```

These commands assume the committed graphics lockfile. For a linked
worktree follow the [local Cargo instructions](../../explanation/rust-bindings.md#verify-each-workspace).
The final run needs static archives for both projects. For the SDK setup,
see [the Rust guide](../../how-to/use-portico-from-rust.md).

On Linux, run `python3 -B tools/ci/check-rust-consumer.py build ../optics/build`
after the graphics workspace tests have populated Cargo's cache. It stages
the two SDKs and runs an external headless application twice, checking
pixel readback, the loaded shared libraries and static linkage. The client
uses the pinned Git dependencies and a temporary lockfile.

The normal Cargo run skips tests that need a live desktop or audio device.
On x86-64 GNU/Linux, reproduce the isolated window and audio checks from
the standalone CI job with Sway and the private PipeWire tools installed.
These commands also work with `PORTICO_BUILD_DIR` pointing at a platform-only
build.

```sh
CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_RUNNER="python3 -B $PWD/tools/ci/wayland.py run" \
  cargo test --locked -p portico-window --test handler -- --include-ignored
CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_RUNNER="dbus-run-session -- python3 -B $PWD/libs/audio/tests/pipewire.py --run" \
  cargo test --locked -p portico-audio --lib -- --include-ignored
```

Use the runner variable for your target triple on other hosts. The file
dialog smoke test requires an interactive user session and remains opt-in.

## Add a Test

Choose the narrowest suite that observes the failure. Register the test
with its owning module, confirm it fails on the old behaviour, run the
focused case after the fix, then run the default suites. For public API
changes, exercise the matching safe and raw Rust interfaces.

## Replay fuzz inputs

```sh
meson setup build-fuzz -Dtests=true -Dfuzz=true \
  -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)"
meson test -C build-fuzz --suite fuzz --print-errorlogs
```

This replays the committed UI store corpora. Keep new regression cases
small and retain the failing input alongside a deterministic test.

## Manual or Example Verification

For changes to window decorations, input methods or display pacing,
record the host OS, compositor or desktop, scale, device, steps and
visible result. Use the [release procedure](release.md#manual-pre-release-smoke-run)
for pre-release verification.
