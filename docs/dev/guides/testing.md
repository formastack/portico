# Testing

## Scope

Configure with `-Dtests=true` using [setup](setup.md#configure). Portico
tests native event delivery, UI state, frame composition and the public
application shell. Run the Optics test suite in its own checkout for
renderer, shader, image, text or device changes.

The Android tooling tests use the device qualification policy in the matching
Optics checkout. Set `PORTICO_OPTICS_SOURCE` if it lives elsewhere. With only
the native SDK installed, Meson reports this test as skipped.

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

#### Android verification

```sh
meson test -C build test_android_recovery test_android_services android_tooling
```

These are desktop checks. For packaged Activities, Java integration and
process restart, use [Android qualification](android-qualification.md).

#### macOS verification status

macOS CI remains disabled. Record any local hardware evidence separately.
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
cargo fmt --all --check
cargo clippy --workspace --all-targets --locked -- -D warnings
cargo test --workspace --locked
OPTICS_STATIC=1 cargo test --workspace --locked
```

The final run needs static archives for both projects. For the SDK setup,
see [the Rust guide](../../how-to/use-portico-from-rust.md).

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
