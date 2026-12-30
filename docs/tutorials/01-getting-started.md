# Getting Started

Build and launch a Portico widget application on Wayland. This tutorial
uses the optional Optics integration. To use only native services or your
own renderer, follow the [standalone build](../how-to/build-and-run.md#1-configure-and-build).

## Step 1 — Prepare the Environment

You need a C23 compiler with `#embed` support, Meson 1.8 or newer, Ninja, `slangc` (from a
recent Vulkan SDK or the pinned Slang release), and the development libraries
used by the default feature set. Tests also need Python 3.11 or newer
and SPIRV-Tools. On Debian or Ubuntu, install the system
packages with:

```bash
sudo apt-get install -y --no-install-recommends \
  build-essential meson ninja-build pkg-config vulkan-tools python3 spirv-tools \
  libvulkan-dev vulkan-validationlayers mesa-vulkan-drivers \
  libfreetype-dev libharfbuzz-dev libfontconfig1-dev libfribidi-dev \
  libwayland-dev wayland-protocols libxkbcommon-dev
```

Ubuntu's archive does not ship `slangc`; install the official release from the
Slang project (or a recent Vulkan SDK) and ensure it is on `PATH`.

If the distribution compiler is older than GCC 15 or Clang 19, install a
newer compiler and select it with `CC` when configuring Meson.

Confirm that a Vulkan 1.3 implementation is visible:

```bash
vulkaninfo --summary
```

At least one device should report `apiVersion` 1.3 or newer. To use Lavapipe
for headless development, run `export OPTICS_GFX_ALLOW_SOFTWARE_DEVICE=1`
in the shell where you run examples and tests.

## Step 2 — Build the two projects

Start from Portico with a matching Optics checkout in `../optics`.

```sh
meson setup ../optics/build ../optics
meson compile -C ../optics/build
meson setup build -Drender=enabled -Dtests=true -Dexamples=true -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)"
meson compile -C build
meson test -C build
```

## Step 3 — Launch the application

In a Wayland session run `./build/examples/getting_started/hello_app`.
Click the button and observe the counter. Press Esc to close the window.
Inspect the [source](../../examples/getting_started/hello_app.c), then
[draw directly on a window](02-first-2d-app.md).
