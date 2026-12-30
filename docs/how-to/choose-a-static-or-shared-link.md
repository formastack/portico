# Choose a Static or Shared Portico Link

Choose shared libraries during development to replace a native build without
relinking your application. Static archives simplify distribution when the
target lacks matching native packages. The same choice applies to Portico
and Optics because both access the same graphics device.

## The configurations

| Request | Behaviour |
| --- | --- |
| Default | Prefer shared libraries. Use archives on a static-only installation. |
| Cargo feature `static` | Require static archives and private native dependencies. |
| `OPTICS_STATIC=1` | Force static linkage across the dependency graph. |
| `OPTICS_DYNAMIC=1` | Require shared libraries even if a crate enabled `static`. |

Environment switches take precedence over Cargo features.
`PKG_CONFIG_ALL_STATIC` and `PKG_CONFIG_ALL_DYNAMIC` also apply. Opposite
requests from environment variables fail the build.

To link the complete application shell statically, use this dependency.

```toml
[dependencies]
portico-app = { path = "../portico/crates/portico-app", features = ["static"] }
```

The feature propagates through the Portico wrappers to `optics-gfx`.
The helper checks for every native archive and runs pkg-config with
`--static` to include private dependencies. System libraries can still load
dynamically. If the application also depends on another branch such as
`optics-text`, enable the same feature there.

## Preparing the native builds

[Build both projects](use-portico-from-rust.md#2-build-the-native-libraries)
with the default `-Ddefault_library=both` for both modes. Choose
`-Ddefault_library=static` or `-Ddefault_library=shared` for one mode.
Use the same setting for both Meson builds.

To check the uninstalled packages after following that guide, run these
commands in the same shell.

```sh
export PKG_CONFIG_PATH="$PORTICO_BUILD_DIR/meson-uninstalled:$OPTICS_BUILD_DIR/meson-uninstalled"
pkg-config --modversion portico-app optics-gfx
pkg-config --static --libs portico-app
```

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Missing archive or import library | Check both build directories and the selected Meson library type. |
| Conflicting link mode | Inspect `OPTICS_STATIC`, `OPTICS_DYNAMIC`, pkg-config overrides and Cargo features. |
| Unresolved native symbols in a static build | Check the private dependencies shown by `pkg-config --static --libs portico-app`. |
| Shared objects missing at startup | Follow the [runtime path setup](use-portico-from-rust.md#5-make-the-shared-libraries-loadable). |
