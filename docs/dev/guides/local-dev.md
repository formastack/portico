# Local Development

## 1. One Build Tree, One Source of Truth

Start with [setup](setup.md#configure). The two projects have separate
Meson builds. For local edits, use the same build directories in Meson,
Cargo and your editor. From the Portico root, select them with absolute
paths.

```sh
export OPTICS_BUILD_DIR="$(realpath ../optics/build)"
export PORTICO_BUILD_DIR="$(realpath build)"
```

Build Optics before Portico whenever its public headers or libraries
change. Meson in Portico sees Optics through pkg-config and cannot rebuild
the other project's sources. For changes to the SDK version or prefix,
reconfigure with a matching SDK and check the selected dependency versions.

## 2. The Daily C Loop

```sh
meson compile -C "$OPTICS_BUILD_DIR"
meson compile -C "$PORTICO_BUILD_DIR"
meson test -C "$PORTICO_BUILD_DIR" --print-errorlogs
```

After a Portico-only edit, target the layer you changed. Meson builds the
selected tests and their dependencies.

| Area | Command from Portico |
| --- | --- |
| Native input | `meson test -C build test_platform_input test_event` |
| Frame and display pacing | `meson test -C build test_frame_mailbox test_display_pacer present_damage` |
| UI layout and interaction | `meson test -C build test_input interaction_session ui_steady_damage` |
| Steady-state allocation | `meson test -C build test_zero_alloc` |
| Application shell | `meson test -C build test_host_binding app_driver app_static_frame` |
| Android host callbacks | `meson test -C build test_android_services test_android_recovery` |

For interactive testing, compile the examples with `-Dexamples=true`.
Run `./build/examples/getting_started/canvas_window` to isolate the window
and canvas path or `./build/examples/showcase/widget_gallery` for widgets.
These examples require a graphical session. Close the window to exit.

## 3. Run Through Cargo

After changing the C API, compile the native libraries before rebuilding
the Rust bindings. The raw bindings are generated in Cargo's output tree.

```sh
cargo test --locked -p portico-app --test headless_e2e headless_app_e2e_cpu
cargo test --locked -p portico-ui
cargo test --locked -p portico-platform
```

To exercise a real window, run `cargo run --locked -p portico-app --example hello`
in a graphical session. For application consumers, see
[Use Portico from a Rust Project](../../how-to/use-portico-from-rust.md).

## 4. Debugging

Keep symbols in the development build. Start with the failing command
and environment in `build/meson-logs/testlog.txt`. A debugger attached to
a single test avoids the parallel test runner. Build the target first,
then use `gdb --args ./build/libs/window/tests/test_platform_input` on Linux.

For UI diagnostics, compile with `-Ddevtools=enabled`. Applications using
the environment-controlled developer tools mode honour
`PORTICO_DEVTOOLS=open`. Verify the same interaction without the overlay.
Use [sanitizer builds](testing.md#sanitizers) to investigate ownership
and memory errors.

### Capturing frames

Use `PORTICO_WINDOW_CAPTURE` with a PPM file path to inspect the submitted
image on a supported backend. `PORTICO_WINDOW_CAPTURE_INTERVAL_MS`
controls readback frequency. Disable readback before timing frames.

For Wayland pacing, record a bounded live trace in a fresh directory.
With the showcase examples built and an active desktop session, run the
following commands. Replace 60 with the output's actual refresh rate.

```sh
trace_dir=$(mktemp -d)
PORTICO_TRACE_PACE_FILE="$trace_dir/shutdown.trace" \
  python3 -B tools/probes/capture_wayland_pace.py --duration 30 \
  "$trace_dir/client.live" -- ./build/examples/showcase/default_theme --pace-label
python3 -B tools/probes/analyze_wayland_pace.py "$trace_dir/client.live" \
  --hz 60 --output physical --workload continuous
```

The collector enables `PORTICO_TRACE_PACE` and forwards nonblocking
datagrams from each writer. Check ordinal gaps and the shutdown counters
for overwritten events and lost datagrams. The output paths must be new.
Use `--output headless` for a virtual compositor and `--workload interaction`
when updates are demand-driven.

A `present` event measures the client call. A `presented` event reports
compositor feedback. Check `presentation_clock_id` before comparing
timestamps. A pending callback from a bufferless commit can be replaced
by a new paint, while a callback from a real submission paces the next
frame. Inspect `decision`, `acquire` and `present` records together.

The analyzer includes idle and occluded intervals. A short capture helps
diagnose a stall. For [hardware qualification](release.md#wayland-hardware-qualification),
record visibility independently, check the hardware clock and completion
flags and compare with an uninstrumented baseline.

## 5. Hot Reload and the Edit Loop

A shared build lets you restart the program after replacing native
implementations. Restart the process to load the updated libraries.
Rebuild bindings and consumers after a header change. Static builds
also need relinking after native implementation changes.

## 6. Unit Tests While Iterating

Use `meson test -C build --list` to identify the configured tests and
`meson test -C build --suite unit` for a quick local pass. Before
submission run [the default suites](testing.md#running-tests), the
[Rust checks](testing.md#rust-workspace) and [formatting](setup.md#formatting).

## 7. Common Failures

- If pkg-config reports no exact match, inspect both Optics and Portico
  package versions in the selected `meson-uninstalled` directories.
- If a binary loads an outdated library, inspect the Linux loader's
  resolution with `ldd` on a trusted local binary.
- If a window test skips, check the configured backend, session and
  [conformance prerequisites](testing.md#cross-platform-verification).
