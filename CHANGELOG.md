# Portico changelog

## [Unreleased]

## [0.0.11] - 2027-01-02

- Graphics builds use [Optics 0.0.146](https://github.com/formastack/optics/releases/tag/v0.0.146),
  restoring Rust 1.85 MSRV compatibility in `optics-gfx` and exporting
  `gfx_root` Cargo metadata for downstream Slang shader compilation.

Physical display timing, audio and controller hardware, Android devices
and macOS Metal 4 were not verified for this release.

## [0.0.10] - 2027-01-02

- Graphics builds use [Optics 0.0.145](https://github.com/formastack/optics/releases/tag/v0.0.145),
  adding safe Rust Vulkan bindless compute, storage buffers, `HOST_CACHED`
  synchronous DMA readback, and `RGBA32_SFLOAT` uploads. Rebuild native
  libraries and Rust bindings together.
- Request optional `OPTICS_GFX_DEVICE_FEATURE_DMABUF` on Linux in `render`
  device creation so downstream applications can perform DMA-BUF zero-copy
  interop when supported by the Vulkan driver.
- Expose `PrepareHost<'a>` and `AppBuilder::on_prepare` in `portico-app` so
  applications can execute host/GPU compute work on Portico's shared Optics
  device immediately before each UI build.

Physical display timing, audio and controller hardware, Android devices
and macOS Metal 4 were not verified for this release.

## [0.0.9] - 2027-01-02

- Graphics builds use [Optics 0.0.144](https://github.com/formastack/optics/releases/tag/v0.0.144)
  with the Direct3D 12 shader fix for Windows ARM64 WARP. Rebuild native
  libraries and Rust bindings together. Standalone platform services
  continue to build without Optics.
- New input, UI damage and surface changes take precedence over frame
  skipping. Held buttons and ongoing text composition no longer force
  custom content to repaint on every tick. Media hosts can skip a frame
  while keeping the display cadence active.
- Unified client-side caption regions (`portico_window_set_caption_regions`,
  [ADR-0007](docs/adr/0007-client-caption-regions.md)) across Win32 and Wayland
  with optional logical `resize_border`.
- Replaced `portico_window_record_mark_static` and
  `portico_window_request_frame_skip_render` with typed
  `portico_window_set_frame_policy` (`PRESENT` / `SKIP` / `STATIC`), added
  Win32 `app_id` (AUMID), `portico_window_get_native_surface`, cross-platform
  `portico_window_file_uri_to_path`, `portico_ui_scrollbar_policy`,
  `portico_ui_slider_opts.{knob_size, custom_paint}`,
  `portico_ui_image_opts.revision` with 64-bit pointer hashing,
  `portico_ui_focused_role`, safe `Ui::with_device` / `Snapshot::submit`,
  `portico_app::verify_abi`, and `portico_build::relay_deps`
  ([ADR-0008](docs/adr/0008-framework-application-boundary-and-primitives.md)).

Physical display timing, audio and controller hardware, Android devices
and macOS Metal 4 were not verified for this release.

## [0.0.8] - 2027-01-02

- Split continuous integration into repository checks, Linux, Windows,
  Android and Rust workflows so contributors can identify which platform
  needs attention. Fuzzing and Wayland soak tests run separately.
- Graphics builds continue to use Optics 0.0.143. Rebuild native libraries
  and Rust bindings together.

## [0.0.7] - 2027-01-01

- Graphics builds use [Optics 0.0.143](https://github.com/formastack/optics/releases/tag/v0.0.143)
  for Direct3D 12 storage kernels and optional WARP fallback. Rebuild the
  native libraries and Rust bindings together. Standalone platform services
  still build without Optics.

Physical graphics devices, audio and controller hardware, Android devices
and macOS Metal 4 remain unverified for this release.

## [0.0.6] - 2027-01-01

- Win32 now honors the client-decoration request. Applications that
  already request it should draw their own window controls. Native frames
  remain the default.
- Publish [caption regions](docs/how-to/window-decorations.md#publish-client-caption-regions-win32-and-wayland)
  with `portico_window_set_caption_regions` in C or
  `window_set_caption_regions` in Rust. Win32 handles dragging, resize
  edges, the system menu, double-click and Windows 11 Snap Layouts.
  The maximize region consumes pointer clicks. Applications keep painting
  the button and handling keyboard activation.
- Win32 keeps the maximized client inside the monitor work area. Oversized
  initial dimensions use the shell's suggested restore size. Resize and
  title-bar changes survive deferred repaints.
- Graphics packages continue to target Optics 0.0.142. Rebuild consumers
  against the matching Portico headers and libraries.

Windows 11 VM checks covered repeated maximize and restore cycles.
Physical multi-monitor transitions, display timing, audio and controller
hardware, Android devices and macOS Metal 4 rendering remain unverified.

## [0.0.5] - 2027-01-01

- Graphics packages now target Optics 0.0.142. The input, audio and
  gamepad crates still build independently of the graphics SDK.
- Formatted `portico-gamepad`, `portico-render`, and `portico-window` Rust
  sources to match `rustfmt`.

Physical input devices, audio hardware, Android devices and macOS Metal 4
rendering remain unverified for this release.

## [0.0.4] - 2027-01-01

- Graphics packages now target Optics 0.0.141. The input, audio and
  gamepad crates still build independently of the graphics SDK.
- `portico-window` adds 97 layout-independent physical scancodes, 5 mouse
  buttons, and Wayland/Win32/Cocoa pointer lock with relative `POINTER_DELTA`
  events (ADR-0005).
- `portico-audio` adds lock-free `portico_audio_output_{set_paused,is_paused}`;
  `portico-gamepad` adds vendor metadata (`portico_gamepad_get_info`) and
  haptic rumble (`portico_gamepad_rumble`); and the new safe `portico-render`
  Rust crate wraps `RenderBuilder` and `HeadlessBuilder` (ADR-0006).

Physical input devices, audio hardware, Android devices and macOS Metal 4
rendering remain unverified for this release.

## [0.0.3] - 2027-01-01

- Graphics packages now target Optics 0.0.140. The input, audio and
  gamepad crates still build independently of the graphics SDK.
- The pure Rust [`portico-input`](crates/portico-input/src/lib.rs) crate
  maps absolute pointer positions through a fitted viewport and accumulates
  fractional relative motion independently of display scale.
- Android hosts can [keep the screen on and hide system bars](docs/how-to/run-on-android.md)
  through independent C and Rust controls. Pause clears both requests.
- `portico-app` re-exports `UiContext` so shared helpers can accept a UI
  borrowed from `StartHost` or an owned headless UI.

Physical input devices, audio hardware, Android devices and macOS Metal 4
rendering remain unverified for this release.

## [0.0.2] - 2026-12-31

- The graphics packages now require Optics 0.0.139. Renderer-only Rust
  builds skip the native text stack. UI and application builds enable it.
- Rust builds from source now compile each required Portico library
  once in the selected link mode. Applications avoid building unused
  audio and gamepad services, and headless UI builds skip window setup.
- `portico-ui` now omits stale Optics error details when a UI call
  returns a different result code.
- Check the loaded application library with `portico_app::version_matches_headers()`.
  The new `portico_app::HEADER_VERSION` reports the version used by bindgen.
- Use `portico_gamepad::State::button_updates` to synchronize a digital
  control on every poll and preserve short taps reported between polls.
- Use `portico_gamepad::State::button_edges` to process only reported
  transitions, so resuming input with a held button does not repeat a toggle.
- Use `portico_gamepad::trigger_held` to give an analog trigger separate
  press and release thresholds while retaining its raw value.

Physical audio and controller devices, display timing, Android devices and
macOS Metal 4 rendering remain unverified for this release.

## [0.0.1] - 2026-12-31

First independent Portico source release. Migration notes refer to clients
of the combined Optics SDK or development snapshots. Rebuild native and Rust
dependents together.

### Platform and migration

- Stream each Android qualification APK in full so a sibling `.idsig`
  cannot silently switch the startup test to incremental installation.
- Keep Android SDK linker flags relative to the consumer’s NDK sysroot
  when Meson prefers static libraries.
- **Breaking version check.** Pass the exact header version to each
  `*_version_check`. Use `*_version_number` for version ordering.
- Target [Optics 0.0.138](https://github.com/formastack/optics/releases/tag/v0.0.138) for graphics. Platform-only
  packages still have no Optics dependency.
- **Breaking drag API.** Remove the unused UI source `preview_rect`.
  Deliver drops only through the drop handler. Respect allowed source
  actions and report the negotiated result. Text targets accept copies.
  Rust receives the full staged text instead of a 1,023-byte prefix.
- Keep long Wayland editor contexts within the text-input-v3 message limit.
  Report both selection endpoints, restart composition when changing fields
  and ignore late replies from the previous editor.
- Keep Wayland clipboard and drag transfers within the window lifetime.
  Reject incomplete reads and cancel pending transfers during teardown.
  Clear pending broken-pipe signals before transfer workers exit.
  Headless paste delivery now occurs between frames.
- Preserve lifecycle events across callbacks and discard incomplete UTF-8
  sequences at input buffer boundaries. Report recording failures during
  replay and reject stale pixel reads after a failed headless step.
- Scope Rust startup and recording handles to the host callback. Helpers
  with explicit types should accept `&mut UiContext<'_>` or
  `&mut RecordCommands<'_>`. See the [migration guide](README.md#migrate-an-existing-client).
- Build the native SDK in public CI from the Optics commit pinned in the
  graphics workspace. Android example builds respect local Cargo patches
  and select static linkage even with desktop dynamic defaults.
- Prefer `NDK_HOME` consistently for Android builds. Skip incompatible
  platform toolchains and build Rust NativeActivity glue with the NDK
  selected by Meson.
- Check installed libraries with a downstream Rust client. Reject
  incomplete Wayland timing evidence and surface virtual audio service
  failures even after a successful client run.
- Deliver Android input on the next raw frame, refresh native dimensions
  on resize and end active gestures before pause and close. Cancel held
  controller input when Android stops delivering events.
- Use `portico_android::main!(run, with_activity)` for bounded Activity
  snapshots and optional controller forwarding. C and Rust omit snapshots
  above 64 KiB. The existing directories-only entry remains available.
- Add explicit `AppDirs::create_all()` and reject paths with NUL, parent
  components or a cache root covering persistent storage. Android directory
  lookup, input services and controller discovery share JNI attachment rules.

- Build native windows, events, PCM output and controllers independently
  of Optics. The root Cargo workspace also provides application directories
  and Android startup. The graphics workspace lives under `crates/`.
- **Breaking window ABI change.** Use `portico_window_run` with
  your own renderer. Optics device callbacks, Canvas recording and pixel
  readback move to `portico-render`. Observe pause and resume through
  `on_event`. Rebuild all native and Rust consumers.
- Rust event callbacks now borrow `&portico_window::Event`. Return
  `false` to consume droppable events. The native and headless app drivers
  share callback handling and keep Rust unwinding outside C.
- Drain accepted main-thread posts before teardown. Reject ambiguous
  worker posts when multiple headless sessions are running.
- Report the failing graphics operation during presentation setup. Preserve
  device failures across Android surface replacement.
- Start the Wayland frame callback timeout at buffer commit. Report a
  stalled submission separately so slow startup cannot cancel a pending
  callback before the first buffer reaches the compositor.
- Keep Wayland event handling responsive during a threaded buffer commit.
  Preserve the pending frame through idle periods, recover a missing
  presentation ticket and drain accepted posts before joining the worker.
  Pacing reports include submission stalls and the slowest submission gap.
- Match Wayland presentation feedback to the submitted frame and its
  geometry. Cancel unused feedback on abandoned frames. The pacing
  report separates size changes, steady sizes and unknown geometry.
- Reuse Wayland buffers across nearby window sizes when the compositor
  supports cropping. Keep the visible pixels and frame captures at the
  requested size. Plan both buffer axes together during sustained growth
  or shrinkage and keep rounded axes exact at fractional scales.
  The isolated `drag` workload and pacing reports link size
  changes to first submissions and presentation feedback, separating
  frames that needed a surface resize from frames that reused storage.
- Keep Win32 wakeups pending across nested message loops, release
  pending clipboard requests on shutdown and balance OLE initialization.
  Drain accepted callbacks and service synchronous window messages while
  joining the presentation worker.
- Preserve raw frame input across skipped paints on Win32 and Wayland.
  Apply new Win32 display scales before resizing, track pixel-only changes
  and honor single-axis size limits. Release mouse capture on cancellation
  and reset interrupted UTF-16 input on focus and IME transitions.
- Terminate committed UTF-8 scalars for Windows and Android event callbacks.
  Validate the initial WASAPI packet before reporting a working output.
  Keep XInput controller IDs stable across transient sampling errors.
- Verify the installed Android SDK and run native C and Rust tests on
  one device without installing an app. Both the independent platform
  build and the combined SDK exercise AAudio with silent samples.
- Report loss of a PipeWire output when the server remains alive. Publish
  Linux controller state at input report boundaries and commit Android
  device scans only after successful enumeration.
- Extract the native window hosts, UI toolkit and application shell from
  Optics. Install Portico headers, libraries and pkg-config files separately.
  The [migration guide](README.md#migrate-an-existing-client) covers C,
  Rust and Android entry points.

### Platform coverage

- CI covers isolated Wayland sessions, Windows builds and Android cross
  builds. Android Activity behavior, physical displays, audio devices and
  controller hotplug require target hardware qualification. macOS CI was
  not run for this release.
