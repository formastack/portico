# Project layout

Each library has public headers under `include/portico`, private code under
`src` and local tests under `tests`. See the [dependency rules](standards/architecture.md).

| Area | Location |
| --- | --- |
| Native backends and host contracts | [window](../../libs/window/) |
| UI engine, widgets and motion | [ui](../../libs/ui/) |
| Application shell | [app](../../libs/app/) |
| Safe bindings, raw bindings, directories and Android startup | [Rust workspace](../../crates/) |
| End-to-end consumers and benchmarks | [public API tests](../../tests/portico/) |
| Android packaging and SDK verification | [Android tools](../../tools/android/) |
| Reference hosts | [examples](../../examples/) |

Build against the Optics SDK through pkg-config. For Rust, check out the
matching source tree at `../optics` to let Cargo resolve the path dependencies.
