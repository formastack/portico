# Local Development

## Isolate the graphics workspace

Keep the primary checkout on the pinned SDK. In the linked Portico worktree,
copy [the shared template](../../../.cargo/local.toml.example) to
`crates/.cargo/config.toml` only if absent. Adjust paths in that ignored
copy. Run Cargo from `crates/` so it loads the override. From the repository
root, review `git diff --cached -- Cargo.lock crates/Cargo.lock` and keep
path-based changes to the graphics lockfile out of release commits.

## 1. One Build Tree, One Source of Truth

Start with [setup](setup.md#configure). For native services alone, use
`meson test -C build-native` and
`PORTICO_BUILD_DIR="$PWD/build-native" cargo test --workspace --locked`.
The rest of this guide uses the optional graphics profile.

Portico and Optics have separate Meson builds. For local edits, use the same build directories in Meson,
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
| Audio queue and device API | `meson test -C build audio_queue audio_api` |
| Controller connections | `meson test -C build gamepad_connections` |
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
cargo test --manifest-path crates/Cargo.toml --locked -p portico-app --test headless_e2e headless_app_e2e_cpu
cargo test --manifest-path crates/Cargo.toml --locked -p portico-ui
cargo test --locked -p portico-platform
```

To exercise a real window, run `cargo run --manifest-path crates/Cargo.toml --locked -p portico-app --example hello`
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

Match records by `pulse`. The 200 ms callback watchdog starts when the
presenter reports a successful buffer commit. A bufferless request commits
immediately. A slow acquire or present can therefore span the first 200 ms
poll without causing a callback timeout. If neither a commit nor a frame
callback is observed within two seconds, the loop reports one
`submission_stall` for the pulse. The presentation worker checks for a
missing ticket before requesting a repaint. A slow draw keeps its callback
and presentation feedback. The event thread can process posts while the
worker holds the surface lock. An inline draw still runs on the event
thread, and shutdown waits for any running driver call to return.

`observed_submission_stalls` counts explicit stall records, including
overwritten events when shutdown counters are available. Older clients
logged these warnings only on stderr. The `slowest_submission` entry
measures the longest interval between two successful client presents.
The stage timings belong to the ending call. Some timings overlap, so
adding them can overstate the delay. Missing or ambiguous fields are
`null`. The soak summary also reports `longest_submission_gap_s`, which
includes the start and end of the capture.

For each `resize`, `resize_latency` joins the configure generation to the
first successful `present` of that generation on the client clock. The
resize event's pulse can belong to the previous frame. Superseded or
ambiguous generations remain unmatched. Traces without resize events
report `null`. A `request` on the presenting pulse splits the latency into
two stages when its timestamp is unambiguous. None of these durations
measures the time until the frame becomes visible.

On a `present`, `width` and `height` count visible device pixels.
`backing_width` and `backing_height` describe storage. Compare `cropped`
and `recreated` independently. A newly allocated buffer can include spare
space. `resize_ns` is part of `acquire_ns`. A positive value counts one
submission that needed a resize, including any exact-size retry. Zero
means reuse and a negative value means the presenter did not measure it.

The analyzer joins a request to its terminal `presented` or `discarded`
event by pulse and feedback object ID. IDs can be reused on later pulses.
It then matches successful submissions across both writers. Duplicate or
backwards timestamps are counted and leave the last good timestamp intact.
Legacy traces without geometry remain readable but cannot verify pairing.
Check `unmatched_presented` and `invalid_feedback_pulses` before using the
breakdown in `intervals_by_size`. It compares adjacent displayed buffers.
Changed sizes indicate correlation with a resize. Retries and ambiguous
matches have unknown geometry. All groups contribute to the raw totals.
An explicit retry does not identify the reason, so `present_timeouts`
is unknown when retries occur.

Use `resize_pacing` to investigate long intervals during a drag. It starts
with adjacent presentation reports whose visible sizes differ. A pair
matches only if the ending pulse is the first successful submission for a
unique resize generation. If that pulse was discarded, a later submission
of the same size cannot substitute for it. Unmatched pairs and their slow
intervals stay in the totals. No observed changes gives `null`.

The groups `recreated`, `not_recreated` and `unknown` use the resize
measurement of that first submission. Only the interval threshold uses
the presentation clock. The offsets below use the client's monotonic
clock. They can be negative when feedback is delivered late or before
the present call returns on another thread.

| Offset | Start | End |
|---|---|---|
| `previous_feedback_to_configure_ms` | Previous feedback received | New size received |
| `previous_feedback_to_present_ms` | Previous feedback received | First successful present returned |
| `configure_to_feedback_ms` | New size received | Corresponding feedback received |

During a resize transaction a compositor can temporarily display a saved
copy of a buffer. A surface's feedback can omit that output update even
when the compositor sampled the copy. Retain the raw feedback interval.
Use independent output evidence to determine what reached the display.

The analyzer includes idle and occluded intervals. A short capture helps
diagnose a stall. For [hardware qualification](release.md#wayland-hardware-qualification),
allow startup time in addition to the 30 minutes of feedback, for example
with `--duration 1830`. Record visibility independently, check the hardware
clock and completion flags and compare with an uninstrumented baseline.
A reported nonzero refresh period that disagrees with `--hz` to the nearest
whole Hz requires review. Both workloads flag gaps over 50 ms.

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
