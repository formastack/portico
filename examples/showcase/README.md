# Showcase Examples

These applications use Portico's window, UI and app libraries with
Optics graphics and text. For smaller examples, see the
[starters](../getting_started/)
([ADR-0171](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0171-curated-examples-taxonomy-and-showcase-design-system.md)).
For the Android NativeActivity host example, see
[`examples/android/`](../android/) and the
[Android guide](../../docs/how-to/run-on-android.md).

```sh
meson setup build -Dexamples=true -Dpkg_config_path="$(realpath ../optics/build/meson-uninstalled)"
meson compile -C build
./build/examples/showcase/widget_gallery
./build/examples/showcase/default_theme
```

| Demo | Kind | Description |
|------|------|-------------|
| `widget_gallery` | interactive | Multi-page desktop UI shell: typography, controls, layout & data, overlays & DnD, and motion |
| `default_theme` | interactive | Zero-override visual audit of Portico's stock default themes (`Dark`, `Light`) |

For walkthroughs, hotkeys, and build options, see
[Run and Explore the Examples](../../docs/how-to/run-and-explore-examples.md).
