# Choose a Static or Shared Portico Link

Choose shared libraries during development to replace a native build without
relinking your application. Static archives simplify distribution when the
target lacks matching native packages. Platform applications can choose
linkage independently. If you use the Optics adapter, choose the same
link mode throughout the graphics dependency graph.

## The configurations

| Request | Behaviour |
| --- | --- |
| Default | Prefer shared libraries. Use archives on a static-only installation. |
| Cargo feature `static` | Require static archives and private native dependencies. |
| `PORTICO_STATIC=1` or `PORTICO_DYNAMIC=1` | Request static or shared libraries in the standalone platform workspace. |
| `OPTICS_STATIC=1` or `OPTICS_DYNAMIC=1` | Request static or shared libraries across both projects, including the Portico platform crates. |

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

For native services, use the [standalone build](build-and-run.md#native-services).
To verify the window package in isolation, run the following from Portico.

```sh
PKG_CONFIG_PATH="$PWD/build-native/meson-uninstalled" pkg-config --static --libs portico-window
```

For the application shell, [build both projects](use-portico-from-rust.md#2-build-the-native-libraries)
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
| Conflicting link mode | Inspect `PORTICO_STATIC`, `PORTICO_DYNAMIC`, `OPTICS_STATIC`, `OPTICS_DYNAMIC`, pkg-config overrides and Cargo features. |
| Unresolved native symbols in a static build | Check the private dependencies shown by `pkg-config --static --libs portico-app`. |
| Shared objects missing at startup | Follow the [runtime path setup](use-portico-from-rust.md#5-make-the-shared-libraries-loadable). |
