# How to run and explore interactive examples

Portico organizes its desktop examples into two curated tiers ([ADR-0171](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0171-curated-examples-taxonomy-and-showcase-design-system.md)), alongside an experimental Android host:

- **`examples/getting_started/`** — minimal, single-concept starters for learning each architectural path.
- **`examples/showcase/`** — flagship desktop UI applications sharing a unified design system (`examples/showcase/common/design.h`).
- **`examples/android/`** — NativeActivity host packaged via `tools/android/` (see [Run on Android](run-on-android.md)).

For build configuration, the startup handshake, and failure diagnosis, see
[Build and Run from Source](build-and-run.md).

---

## 1. Build Configuration

Enable examples via Meson and compile:

```bash
meson setup build -Drender=enabled -Dexamples=true -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)"
meson compile -C build
```

The Vulkan starter `shader_window` builds on Linux only.
With `-Dui=false`, Meson omits `hello_app` and both showcases.
Binaries are placed under `./build/examples/getting_started/` and `./build/examples/showcase/`.

---

## 2. Flagship Showcases (`examples/showcase/`)

### `widget_gallery` — Multi-Page Desktop UI Showcase

Demonstrates `portico_ui`, `portico_app`, `portico_window`, and `optics_text` in a cohesive desktop shell with a resizable sidebar (`portico_ui_split_handle`), dark/light theme polarity toggle, text-scale selector, and reduced-motion toggle:

1. **Typography** — optical type scale, Sans/Serif/Mono switching, CJK + Latin + BiDi shaping.
2. **Controls** — button variants, checkboxes, segmented controls, sliders, IME-aware text editing.
3. **Layout & Data** — closable TabStrip, responsive 3-column Grid cards, TreeView, sortable/resizable DataGrid.
4. **Overlays & DnD** — anchored popup menu, centered modal dialog, native drag-and-drop source and drop zone.
5. **Motion** — interactive closed-form spring physics playground (`<portico/ui/motion.h>`).

```bash
./build/examples/showcase/widget_gallery
```

Press **`Ctrl+Shift+I`** (or **`Cmd+Option+I`** on macOS) at any time in debug builds to toggle the built-in runtime DevTools (Elements, Rendering with zero-damage overlays, Frame, and Input & A11y panels, plus element picking). See [Inspect and Debug a UI](inspect-ui.md) for usage, compile-time gating, and host integration details.

### `default_theme` — Zero-Override Stock Theme Audit

Renders Portico's built-in `Dark` and `Light` themes with zero per-widget style overrides to audit default proportions, contrast, and interaction states:

```bash
./build/examples/showcase/default_theme
```

---

## 3. Minimal Starters (`examples/getting_started/`)

| Binary | Libraries | What it teaches |
| :--- | :--- | :--- |
| `build/examples/getting_started/hello_app` | `app`, `ui`, `render`, `window`, `gfx`, `text` | Minimal windowed GUI app with an interactive click counter following the system theme. |
| `build/examples/getting_started/canvas_window` | `render`, `window`, `gfx` | Native window drawing 2D vector geometry without linking `ui`. |
| `build/examples/getting_started/shader_window` | `render`, `window`, `gfx` | A full-screen fragment shader in a real window: a **caller-owned** graphics pipeline whose target format comes from `optics_gfx_frame_get_target_info`. Edit the shader, rebuild, rerun (ADR-0200). |
