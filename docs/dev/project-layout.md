# Project layout

Each C library has public headers under `libs/<module>/include/portico`,
private code under `src` and local tests under `tests`. The
[umbrella header](../../include/portico/portico.h) exposes the components
selected by [Meson](../../libs/meson.build).

| Area | Location |
| --- | --- |
| Native backends and host contracts | [window](../../libs/window/) |
| PCM output and device callbacks | [audio](../../libs/audio/) |
| Controller discovery and polling | [gamepad](../../libs/gamepad/) |
| Optics integration, frame packets and offscreen drawing | [render](../../libs/render/) |
| UI engine, widgets and motion | [ui](../../libs/ui/) |
| Application shell | [app](../../libs/app/) |
| Rust bindings and native build helpers | [crates](../../crates/) |
| Private directory discovery and NativeActivity entry | [portico-platform](../../crates/portico-platform/) and [portico-android](../../crates/portico-android/) |
| End-to-end consumers and benchmarks | [public API tests](../../tests/portico/) |
| Android packaging and SDK verification | [Android tools](../../tools/android/) |
| Reference hosts | [examples](../../examples/) |

## Build boundaries

The [root workspace](../../Cargo.toml) and `-Drender=disabled` Meson
profile work from this repository alone. Keep native service dependencies
in the root workspace. Each workspace has its own lockfile.

The optional graphics packages use the public Optics SDK via pkg-config.
The [Rust graphics workspace](../../crates/Cargo.toml) pins its Optics
crates to a Git revision. CI builds the native SDK from the same revision.
Local worktrees can override the crates with a Cargo patch. See the
[dependency rules](standards/architecture.md) and [setup guide](guides/setup.md).
