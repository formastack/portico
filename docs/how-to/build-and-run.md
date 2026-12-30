# Build and Run from Source

Choose a build for [your host](../explanation/application-architecture.md).
Run these commands from the Portico root.

## 1. Configure and Build

### Native services

For your own renderer, or for a program that uses only platform services,
install Meson 1.8+, Ninja, pkg-config, Python 3.11+ and a C23 compiler.
On Linux install the Wayland client, cursor, scanner, protocols and
xkbcommon development packages for live windows. Audio uses PipeWire
0.3.50 or newer. The native profile needs no Optics checkout.

```sh
meson setup build-native -Drender=disabled -Dtests=true
meson compile -C build-native
meson test -C build-native
```

Use `-Daudio=enabled` or `-Dgamepad=enabled` to require that service
during configuration. The [Wayland test](../../libs/window/tests/wayland/test_native_window.c)
shows how to attach a native surface and commit a buffer with your own
renderer. For Android, follow the [platform SDK instructions](run-on-android.md#start-a-rust-application).

### Examples with Optics

The remaining sections cover the windowed graphics examples. Build
[Optics and its prerequisites](../tutorials/01-getting-started.md) first.
Use a separate build tree for the graphics profile.

```bash
meson setup build -Drender=enabled -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)" -Dexamples=true -Dtests=true
meson compile -C build
```

`-Dexamples=true` builds the starters under `examples/getting_started/` and the
showcase under `examples/showcase/`. Without it, only the libraries (and, with
`-Dtests=true`, the test binaries) exist. After changing an option or installing
a missing dependency, reconfigure:

```bash
meson setup --reconfigure build -Dexamples=true -Dtests=true
```

Run the commands below from the repository root with the build tree in `build/`.

---

## 2. What the Build Produces

| Binary | Links | Display required |
| :--- | :--- | :--- |
| `build/examples/getting_started/hello_app` | `app`, `ui`, `render`, `window`, `gfx`, `text` | yes |
| `build/examples/getting_started/canvas_window` | `render`, `window`, `gfx` | yes |
| `build/examples/getting_started/shader_window` | `render`, `window`, `gfx` | yes |
| `build/examples/showcase/widget_gallery` | `app`, `ui`, `render`, `window`, `gfx`, `text` | yes |
| `build/examples/showcase/default_theme` | `app`, `ui`, `render`, `window`, `gfx`, `text` | yes |

The Vulkan starter `shader_window` builds on Linux only.
With `-Dui=false`, Meson omits `hello_app` and both showcases.

## 3. Run the Windowed Programs

The windowed binaries need a live session — Wayland on Linux, DWM on Windows,
Quartz on macOS. All of them run until the window is closed; `Esc` also exits
(`hello_app` and `canvas_window` handle it directly, `widget_gallery` through its
own key map).

A Linux launch with logging enabled can produce the following messages.

```text
[optics_gfx INFO] gfx:0: device created: <GPU> (gfx q=0, xfer q=0, validation=off, headless=no)
[optics_gfx INFO] text:0: <font file> (upem=1000, packed R8 atlas 4096x4096, glyph 'A' = 11x12, 7 fallback face(s))
first frame presented: 1120x760 logical, 2240x1520 device (scale=2.00)
```

The `text:` line appears only for a program that shapes text, so `canvas_window`
(linking `render`, `window` and `gfx`) skips it. The `first frame presented` line reports the logical size, device extent
and scale after the first successful presentation call. The compositor
reports actual display timing separately. If startup stalls after
`device created`, check surface creation and the first frame callbacks.

`xkbcommon: ERROR: ... No Compose file for locale ...` is environment noise from
a missing locale compose table, not a program failure: dead keys fall through as
ordinary keys in the Wayland backend.

```bash
./build/examples/getting_started/hello_app
```

A window titled "Hello, Portico" opens following the system theme, showing a
greeting, a `Clicked N times` label, and a **Click me** button that increments the
counter on each press.

```bash
./build/examples/getting_started/canvas_window
```

Twelve coloured circles orbit the centre of the window while the pointer drives a
rounded-rectangle proxy. Animating geometry proves the frame cadence is running;
pointer tracking without visible lag proves input folding reached the record
callback. Resizing the window must re-solve the geometry
(`portico_window_get_geometry` inside the record callback) rather than stretch a
cached frame.

```bash
./build/examples/getting_started/shader_window
```

A full-screen animated fragment shader — the shape to copy when you want to write
shader code and see it in a window. The pointer moves the field's centre, and the
frame's own clock drives the animation at the display cadence. Its pipeline is
built from `optics_gfx_frame_get_target_info`, so it draws correctly on an HDR or
RGB10A2 surface and at any device-pixel ratio without a hard-coded container
(ADR-0200). Edit
[`examples/getting_started/shaders/shader_window.frag.slang`](../../examples/getting_started/shaders/shader_window.frag.slang),
then `meson compile -C build` and rerun: that is the whole loop. The host push
struct `shader_window_push` in
[`examples/getting_started/shader_window.c`](../../examples/getting_started/shader_window.c)
checks its size against the shader block with `static_assert`.

```bash
./build/examples/showcase/widget_gallery
```

A resizable sidebar, dark/light polarity toggle, 90 %/100 %/115 % text scales, and
a reduced-motion toggle frame five pages:

| Key | Page | First thing to look at |
| :--- | :--- | :--- |
| `1` | Typography | Shaped Latin, CJK, and BiDi lines; Sans/Serif/Mono switching re-shapes without clipping ascenders or descenders. |
| `2` | Controls | Button variants, checkboxes, segmented density, sliders; text field caret, selection, and clipboard round-trip. |
| `3` | Layout & Data | Closable tab strip, responsive 3-column grid, tree view, sortable/resizable data grid. |
| `4` | Overlays & DnD | Anchored popup menu near a window edge, modal backdrop that blocks the controls underneath, drag source dropped into the target below (per-backend support: [ADR-0086](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0086-cross-platform-drag-and-drop-subsystem.md)). |
| `5` | Motion | Closed-form spring playground (`<portico/ui/motion.h>`); toggle reduced motion and confirm the response snaps. |

`Esc` exits.

---

## 4. Validation Layers and GPU Selection

Validation is a **descriptor field**, not an environment variable.
`optics_gfx_device_desc.validation` takes `OPTICS_GFX_VALIDATION_AUTO` (the
default in every in-tree host), `_ON`, or `_OFF`. `AUTO` means "on iff the binary
was built without `NDEBUG`", so a `--buildtype=debug` or `debugoptimized` tree
validates and a `release` tree does not.

Enabling validation is not sufficient on its own: gfx creates
`VK_LAYER_KHRONOS_validation` only when the loader enumerates it, and installs a
debug-utils messenger only when the layer was enabled. Confirm the outcome from
the startup line, which always reports the effective state — with the layer
installed, a debug tree prints:

```bash
[optics_gfx INFO] gfx:0: device created: <GPU> (gfx q=0, xfer q=0, validation=on, headless=yes)
```

`validation=off` in a debug build means the layer is missing — install the
`vulkan-validationlayers` package (or the Vulkan SDK component) rather than
adding a flag. `headless=yes` is informational: it reports the descriptor, not
the absence of a display.

| Variable | Consumer | Effect |
| :--- | :--- | :--- |
| `VK_LOADER_DRIVERS_SELECT` | Vulkan loader | Selects matching driver manifest names, such as `lvp_icd.*` for Lavapipe. |
| `VK_DRIVER_FILES` | Vulkan loader | Uses the specified driver manifest paths. |
| `OPTICS_GFX_GPU_PREFERENCE` | `gfx` device selection | `integrated` / `low-power` biases generic selection toward the iGPU. Ignored when a DRM node is pinned (ADR-0049). |
| `OPTICS_TEXT_FONT` | `text` | Overrides the default (sans-serif) family name before platform discovery. |
| `NO_AT_BRIDGE` | Linux accessibility | Set to `1` to disable the bridge, including explicit bus addresses. |
| `AT_SPI_BUS_ADDRESS` | Linux accessibility | Connect directly to this accessibility bus and bypass session discovery. |
| `PORTICO_WINDOW_A11Y_FORCE`, `GTK_A11Y` | Linux accessibility | Set the first to `1` for immediate activation. When unset, the bridge checks `GTK_A11Y`. Empty, `0` and `none` leave activation to desktop settings (ADR-0103). |

On Linux builds with libsystemd, the startup theme query checks the XDG
Settings portal first. If unavailable, it tries GNOME’s `gsettings` and
falls back to dark if that fails. A successful query can report no
preference. Live updates require the portal and a running window loop.
Color scheme and accessibility preferences have separate callbacks.

To exercise the software Vulkan ICD end to end:

```bash
VK_LOADER_DRIVERS_SELECT='lvp_icd.*' OPTICS_GFX_ALLOW_SOFTWARE_DEVICE=1 \
```

A windowed run on Lavapipe proves the canvas and pipeline path only; interactive
input latency and compositor synchronization are meaningless on a rasterizer.

---

## 5. Read the Output Channels

- **`stdout` belongs to the program.** Libraries never write to it; examples use
  it for their one result line and IPC.
- **`stderr` carries diagnostics.** Pass `optics_gfx_console_logger` as
  `optics_gfx_device_desc.log` to get `[optics_gfx LEVEL] module: ...` lines, and
  call `optics_gfx_get_last_error` after a failure for the message attached to
  the failing call.
- The render adapter reports the failing operation and graphics result on
  `stderr` or Android logcat. For example, `optics_gfx_surface_create failed
  (OPTICS_GFX_ERROR_NATIVE_SURFACE_LOST)` after `device created` points to
  presentation setup. Check the native window lifetime and whether the
  driver can present to the selected compositor.

---

## 6. Report a Run Result

A visual or platform-specific failure is only reproducible if the report states
the environment. Use this header:

```text
[Portico run report]
Platform: Linux (Fedora 42) / Windows 11 23H2 / macOS 26+
Compositor: GNOME 46 (Wayland) / KWin / Sway / DWM / Cocoa
GPU & driver: AMD RX 6800 XT (RADV 24.1.2) / NVIDIA RTX 4080 (555.58) / Lavapipe
Build: meson setup build --buildtype=debugoptimized -Dexamples=true -Dtests=true
Binary: ./build/examples/showcase/widget_gallery
Steps:
  1. Launch, confirm the startup line reports validation=on
  2. Open the page under test (e.g. 4 = Overlays & DnD)
  3. Drag the window across monitors with different scale factors
Observed: <visual artifact, input stall, or crash>
Expected: <correct presentation>
stderr: <log lines, including the device-created line>
```

Report the first failed operation. If the window is blank after the first
successful presentation call, compare captured pixels with the visible result
and check the record and build callbacks, damage region and display timing.

---

## See Also

- [Getting Started](../tutorials/01-getting-started.md) — dependencies, toolchain, and the first build.
- [Run and Explore the Examples](run-and-explore-examples.md) — what each example demonstrates.
