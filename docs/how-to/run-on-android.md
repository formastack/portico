# Run Portico on Android

For the platform SDK alone, start with the
[Rust NativeActivity host](#start-a-rust-application). It runs without
Optics. The application decides how to respond to pause, resume and
storage availability.

Use the [NativeActivity example](../../examples/android/main.c) to run
Canvas alone or the full C stack on an arm64-v8a phone. The example targets
Android API 36 and requires API 33 or later. Check the
[Vulkan device requirements](https://github.com/formastack/optics/blob/main/docs/explanation/vulkan-backend.md#device-selection)
before assuming a phone will work. In particular, a Vulkan 1.3 driver with
only 128 bytes of push constants cannot run the current shaders.

## Build and install the example

Check out compatible versions of `optics/` and `portico/` as siblings.
Run these commands from `portico/`. Each variant builds Optics in a separate
directory first and passes its pkg-config metadata to Portico. For C builds
with a different layout, set `PORTICO_OPTICS_SOURCE` to the Optics checkout.

On a Linux build host, install Python 3, Meson 1.8+, Ninja, pkg-config, JDK 17
with `javac` and `keytool`, and Slang (`slangc` on PATH) for a Git
checkout. Optics provides the Meson wraps for the text dependencies.
Allow network access for a first build or populate the package cache.
Set `ANDROID_HOME` to your Android SDK.

```sh
"$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" \
    'ndk;29.0.14206865' 'platforms;android-36' 'build-tools;36.0.0' 'platform-tools'
export PATH="$ANDROID_HOME/platform-tools:$PATH"
python3 -B tools/android/build.py build-android
adb devices
adb install -r --streaming build-android/ui/portico.apk
adb shell am start -W -n org.portico.demo/org.portico.window.PorticoActivity
```

Use `--streaming` to transfer the complete APK before launch. A matching
`.idsig` file can otherwise cause adb to select incremental installation.
Keep the signing files intact. Test incremental delivery separately if
your deployment uses it.

Both cross file generators try `NDK_HOME`, `ANDROID_NDK_HOME` and the SDK's
side-by-side r29 installation in order, skipping incompatible toolchains.
Passing `--ndk` to a generator requires that exact installation. The
[platform generator](../../tools/android/cross.py) checks C23 `constexpr`
and the Android 13 native toolchain. Graphics builds also need C23 `#embed`
and Vulkan. The Rust helpers set both NDK variables from the selected
Meson compiler. For manual Cargo builds set `NDK_HOME` to that same NDK.
Use a fresh build root if the toolchain changes.

The packager links the
libraries into one `libportico_demo.so`, checks the NativeActivity entry
point, aligns the APK for 16 KiB pages and verifies its debug signature.
Keep the disposable `build-android/debug.keystore` local. Both variants
share the same application ID and signing key within one build root.

The demo has an animated orbit, a bilingual label, an editable name and
a rotation button. Tap the field to open the keyboard and Done to dismiss it.
Touch and drag to move the light. Tap the top-left icon or press R to
request a quarter turn when the editor is unfocused. To test without fonts, UI
or the app shell, use the same commands with the Canvas build.

```sh
python3 -B tools/android/build.py build-android --canvas
adb install -r --streaming build-android/canvas/portico.apk
adb shell am start -W -n org.portico.demo/android.app.NativeActivity
```

## Verify presentation and recovery

Download the Android binaries from a
[Khronos validation layer release](https://github.com/KhronosGroup/Vulkan-ValidationLayers/releases)
and extract the arm64-v8a library. For a local validation build, pass its
path to the packager. Leave the layer out of distributable builds.

```sh
python3 -B tools/android/build.py build-android \
    --validation-layer /path/to/arm64-v8a/libVkLayer_khronos_validation.so
adb install -r --streaming build-android/ui/portico.apk
python3 -B tools/android/smoke.py --apk build-android/ui/portico.apk \
    --cycles 10 --require-validation --pixels --keyboard \
    --services --process-restart --soak-seconds 60 --report build-android/device.json
```

The `--apk` option checks the installed package digest before sending
input and again before reporting success. Select one unlocked test device
with `ANDROID_SERIAL` if necessary. Use the example built from this checkout.
Keep the demo fullscreen and allow it to change orientation. The debug
example keeps the screen on while visible. The script restarts only the
demo, alternates touch and R with `--keyboard`, presses Home and
relaunches it. It never locks the phone or changes rotation settings.
`--pixels` requires Pillow and checks the upright marker and background
in memory after launch, rotation and resume. The test also checks the
process, device creation count, orientation, surface destruction, first
presentation, repeated swapchain recreation and error-level log messages.
It expects the OS to destroy the window on Home and retain the process.
A device that keeps the window alive needs a separate window-loss test.

Use `--services` with the debug UI package only. Android instrumentation
exercises the virtual node provider, focus and button activation. It sends
Chinese text, a supplementary Unicode character, composition, deletion and
selection through InputConnection. Closing and reopening the connection
verifies that the native field supplied the final text. A debug-only link
wrapper reports one synthetic native surface loss and one synthetic device
loss after real presents. The test checks the device and surface creation
counts and requires successful presentation after each recovery. The
expected injected device loss is isolated from the normal loop's log.

`--process-restart` uses `am kill` on the background demo after Home,
returns to its existing task, and checks the saved rotation count under a
new PID. `--soak-seconds` checks that the visible scene changes and samples
process proportional set size (PSS). It writes random `OpticsSoak`
checkpoints with the device's `log` command and uses `logcat -T` and
`-e` to detect gaps as older log entries expire. It never clears logcat.
The JSON report contains the APK
hash, model, page size, GPU, driver, checks run, transitions and memory
samples. A short run cannot establish a
thermal or memory baseline. Use the same procedure without `--services` for
Canvas. Omit `--require-validation` when the layer is absent.

Look for `validation=on` and `first present` in the application's log.

```sh
adb logcat -d --pid="$(adb shell pidof org.portico.demo)" -v brief Portico:V Optics:V vulkan:V '*:S'
```

For release testing, record the device, GPU, OS and driver, check the
text and touch target in both orientations and separately test lock and
unlock on a device you can unlock. Check for GPU validation errors and
long-running thermal or memory regressions independently.

## Test both examples together

From a Linux Git checkout with Pillow, select one dedicated phone and give
each run a new report path. The following short run rebuilds the SDK and
both demos, runs all native tests, then installs validation and locally
test-signed release copies of Canvas and UI in sequence.

```sh
python3 -B tools/android/qualify.py build-android \
    --validation-layer /path/to/arm64-v8a/libVkLayer_khronos_validation.so \
    --cycles 2 --soak-seconds 10 --report build-android/first-run.json
```

The runner stops only `org.portico.demo` between tests. It leaves the UI
release copy installed. Unsigned release artifacts stay under `release/`.
The report records package hashes and measurements after all checks pass.
Omit the cycle and duration options for ten cycles per variant and a
60-second UI animation sample.

## Run native tests on a device

Select one ADB-authorized arm64 device using `ANDROID_SERIAL` if more
than one is connected. Each command rebuilds its own SDK, stages it under
a temporary prefix and links a C23 consumer using the installed pkg-config
metadata and the NDK. Choose a new report path for each run.

```sh
python3 -B tools/android/check_sdk.py build-android --platform-only \
  --device-report build-android/platform-native.json
python3 -B tools/android/check_sdk.py build-android \
  --device-report build-android/paired-native.json
```

The first command tests window, audio and gamepad without Optics. The
second includes Optics, render, UI and app. Add `--rust-tests` to either
command to build and run Rust tests after installing the
`aarch64-linux-android` Rust target. Reports include the device model,
API level, page size, installed library hashes, C test names and optional
Rust test counts. Replace `--device-report FILE` with `--build`
for a host-only build and SDK check without ADB.

To keep the paired SDK, install both build trees into one directory.

```sh
meson install -C build-android/optics-check-sdk --skip-subprojects --destdir "$PWD/build-android/sdk"
meson install -C build-android/check-sdk --skip-subprojects --destdir "$PWD/build-android/sdk"
```

The default prefix under the staging directory is `usr/local`. The private
font archives are linked into `liboptics_text.so`.

The test runner uses a temporary directory under `/data/local/tmp` per test.
It stages the executable and required shared libraries and removes the
directory afterwards. Every configured C test must pass. The runner
matches Rust binaries against the selected Cargo test targets and rejects
empty, skipped or filtered runs. No APK is installed. Both profiles
check that AAudio drains a queue of silent mono and stereo samples.
The paired tests require a working GPU and include rendering against the CPU
reference, compute readback, depth formats, deferred resource destruction,
glyph atlas retirement, text editing and the headless app driver.
Standalone executables use the NDK system font iterator. In an
Android application the framework
font matcher supplies system styling and fallback.

## Prepare release artifacts

```sh
python3 -B tools/android/build.py build-android --release
python3 -B tools/android/build.py build-android --release --canvas
```

Use `build-android/release/{ui,canvas}/portico-unsigned.apk` for external
signing. The release build rejects `--validation-layer`, has no test runner
or recovery injection hooks and never signs with the debug key. The
packager checks the min and target SDK, native dependencies and exports,
DEX contents and 16 KiB alignment. Archive the matching unstripped
`examples/android/libportico_demo.so` under each build directory for crash
symbolication. The application owner supplies versioning, identity and
signing credentials. Verify the signed artifact with `apksigner verify`
and repeat the lifecycle checks on your release test devices.

For a short pacing sample on a signed release build, use a device that
exposes the demo's buffer layer in SurfaceFlinger.

```sh
python3 -B tools/android/smoke.py --cycles 4 --pixels --keyboard \
    --process-restart --frame-times --report build-android/presentation.json
```

The probe finds the demo's layer, waits four seconds without capturing
screenshots and reads the recent [actual presentation timestamps](https://android.googlesource.com/platform/frameworks/native/+/refs/heads/main/services/surfaceflinger/FrameTracker.cpp).
It reports adjacent intervals and their nearest-rank percentiles in
nanoseconds. The history has limited capacity. Only fresh, contiguous
samples count. The probe fails when it cannot identify a unique layer or
obtain at least 30 intervals. This measures display cadence. Use a system
trace for GPU costs, input latency and sustained performance.

Combine `--frame-times` and `--soak-seconds 1800` for a 30-minute run.
Keep the phone awake. The report records 31 separate samples in
`presentation_windows`, with screenshots and PSS reads between windows.
`presentation` holds the final window. The reported display period and
intervals are in nanoseconds.

## Reuse the Android host in Gradle

Build the Java host once per Portico revision with JDK 17 and SDK platform 36.
The [AAR](https://developer.android.com/studio/projects/android-library)
contains the Activity, input and accessibility classes, the shrinker rules
and a library manifest declaring API 33. This step needs no NDK or signing key.

```sh
python3 -B tools/android/aar.py build-android
```

Copy `build-android/portico-window.aar` to the app module’s `libs/` directory.
Add the local dependency in the module’s `build.gradle.kts`.

```kotlin
dependencies {
    implementation(files("libs/portico-window.aar"))
}
```

Declare `org.portico.window.PorticoActivity` or a subclass in your app manifest.
Use `android.app.lib_name` to select your application’s native library. For
example, package `libtimer.so` under `src/main/jniLibs/arm64-v8a/` and set
the value to `timer`. The application owns its launcher, identity, permissions
and native code. Include only one copy of the Java host.

## Build a standalone APK from source

For a project that builds directly against a sibling Portico checkout,
the [build helpers](../../tools/android/build.py) also accept application
resources. Use the same checkout for the native libraries, Rust bindings,
host AAR and packaging helpers. These Python functions are source build
tools and may change with the checkout.

1. Call `build_projects(out, sdk, "ui", release=...)` for a static SDK.
   For a renderer-independent build, use `"platform"` and
   `platform_only=True`. Examples require an explicit `examples=True`.
2. `rust_toolchain(build, out / "optics-ui")` returns the NDK tools
   directory and Cargo environment. Omit the second argument for the
   platform SDK. Build a cdylib with an explicit SONAME matching the module.
3. Supply a [NativeApp](../../tools/android/verify.py), the application's
   manifest, compiled library, [host AAR](../../tools/android/aar.py),
   optional resource directory and asset files to `package_apk`. The helper
   compiles the resources, builds the DEX, aligns and verifies the APK.
   Pass a disposable key path to sign a debug package. Omit it for an
   unsigned release build. The application chooses its package names and
   launcher labels. The demo instrumentation stays with the demo.

## Start a Rust application

Build a Rust `cdylib` with `portico-android`. Register one entry point
and run the window loop synchronously from it. The glue thread receives
owned [application directories](application-directories.md) before the
first surface exists. Keep startup brief and move expensive I/O to a worker.

Use `portico_android::main!(run)` for a function taking just `AppDirs`.
Use `with_activity` when you also need transient state or controllers.
The [UI example](../../crates/portico-app/examples/portico_mobile.rs)
uses this form with `portico-app` and Optics.

```rust
use portico_android::{Activity, AppDirs};
use portico_app::{Application, Config, RunError};

portico_android::main!(run, with_activity);

fn run(dirs: AppDirs, activity: &Activity) -> Result<(), RunError> {
    let history = dirs.data().join("history.sqlite3");
    let mut expanded = activity.saved_state() == [1, 1];
    Application::run(Config::new("History")?, |frame, _| {
        if frame.checkbox("Show history location", &mut expanded) {
            activity.set_saved_state(&[1, u8::from(expanded)])
                .expect("two-byte Activity snapshot");
        }
        if expanded {
            frame.label(&history.display().to_string());
        }
    })
}
```

The first byte selects the application's format version. The second
records the checkbox. An empty or unrecognized snapshot starts collapsed.
Update the snapshot when the value changes. The save callback copies
the latest bytes without invoking application code or accessing storage.
An empty slice clears it. Portico caps each snapshot at 64 KiB
(`window::android::MAX_STATE_SIZE`). A larger update returns
`InvalidInput` and preserves the previous value. A larger restore is
ignored. Android may omit a save or restore. Keep secrets out of
snapshots and persist settings and history separately.

The [platform example](../../crates/portico-android/examples/platform_probe.rs)
runs without Optics. Enable the `gamepad` Cargo feature on
`portico-android`. Call `activity.set_gamepads_enabled(true)` on resume
and pass `false` on pause. Read one snapshot with `activity.poll_gamepads`.
The window loop forwards controller input before keyboard and touch
translation. Losing focus, the input queue or the surface cancels held
controls and resets axes while preserving live connection IDs.
Both controller forwarding and snapshot saves use the
entry point's binding. Calling the low-level `android::bind` yourself
replaces that binding.

Use `Handler::lifecycle` for a raw window or
`portico_app::window::event::lifecycle(event)` in an app's
`on_event` callback. Resume can arrive before the first surface.
Pause can occur without a detach, and Android can replace a surface
while the application stays resumed. Reserve graphics start and stop
callbacks for device resources. Pass `recover_device = true` to
`main!` only if the application can repeat both graphics callbacks.

### Verify two Rust applications with one Java host

From the Portico root, install Rust, libclang and the Android target.
The first three commands need only Portico and the Android build tools.
The last two require the matching Optics checkout at `../optics`.

```sh
rustup target add aarch64-linux-android
python3 -B tools/android/aar.py build-android
python3 -B tools/android/check_rust.py build-android --platform-only --aar build-android/portico-window.aar
python3 -B tools/android/build.py build-android
python3 -B tools/android/check_rust.py build-android --aar build-android/portico-window.aar
```

Both checks link an arm64 library, inspect its NativeActivity entry
point, resolve API 33 imports and verify 16 KiB alignment. With
`--aar` they also package the supplied host classes with each Rust
library and check the final manifest, DEX and native payload. The
unsigned test packages under `build-android/cargo/` use development
Rust builds. These commands never install an application.

| Package | Native library | Graphics requirement |
| --- | --- | --- |
| `org.portico.platform` | `libplatform_probe.so` | No Vulkan requirement. The probe exercises native services without painting a scene. |
| `org.portico.mobile` | `libportico_mobile.so` | Optics with Vulkan 1.3 |

Use your own application ID, library name, release configuration and
signing process when [packaging with Gradle](#reuse-the-android-host-in-gradle).

## Integrate the C libraries

The [Optics cross file generator](https://github.com/formastack/optics/blob/main/tools/android/cross.py)
accepts `--ndk /path/to/ndk` and `--api 35`. For a Canvas-only host using
Portico's event loop, configure both projects with the same cross file.

```sh
python3 -B ../optics/tools/android/cross.py > /tmp/portico-android.ini
meson setup build-android-gfx ../optics --cross-file /tmp/portico-android.ini -Dtext=false
meson compile -C build-android-gfx
meson setup build-android-window --cross-file /tmp/portico-android.ini -Drender=enabled -Dui=false \
    -Dpkg_config_path="$PWD/build-android-gfx/meson-uninstalled"
meson compile -C build-android-window
```

For the complete shared SDK, use the [two-project build](#run-native-tests-on-a-device).
Hosts using NDK
`native_app_glue` bind the looper in `android_main` before `portico_app_run`
or `portico_render_run` for Optics, or `portico_window_run` for a custom renderer.

```c
portico_window_android_bind(&(portico_window_android_opts){.app = app});
```

From Rust (`#[cfg(target_os = "android")]`), use `portico_window::android`
(`BindOpts`, `SaveStateCallback`, `ContentRect`, `bind`, `unbind`,
`content_rect`) to bind the `android_app` pointer before calling
`portico_app::Application::run` and query upright visible content insets.

The binding copies the options and borrows the glue object until Activity
destruction. Run one Portico window at a time per process. The
[manifest](../../examples/android/AndroidManifest.xml) handles configuration
changes in a single Activity. To handle process recreation, validate and copy
`app->savedState` before entering the loop. The optional `save_state` callback
returns borrowed bytes and their size for an immediate copy. Portico
omits null, empty and oversized snapshots. Stay within
`PORTICO_WINDOW_ANDROID_MAX_STATE_SIZE` and validate the format before
use. Keep secrets and durable data out of the snapshot.
If you forward gamepad input through `on_input`, call
`portico_gamepad_android_cancel` in `on_input_cancel`. Input can stop
without a pause or a final button release.
Set `recover_device` only if the host can repeat its complete start and stop
sequence using application state alone. This permits one device restart
during a run. Window recreation on a healthy device needs no such opt-in.

For soft input and accessibility, use the [host AAR](#reuse-the-android-host-in-gradle).
If you build directly from the installed SDK, compile the sources in
`share/portico/android/java` with the app and include the accompanying
`consumer-rules.pro` when shrinking. Both approaches use
`org.portico.window.PorticoActivity` or a subclass with your native library
metadata. The transparent View delegates layout, painting and text ownership
to C. It forwards system bars, display cutouts and keyboard insets. Its
editor works with UTF-16 on Android and UTF-8 byte offsets in the host.
Surrounding text is bounded to 4 KiB on each side of the caret. Password
fields suppress surrounding text. The provider exposes virtual roles,
labels, bounds, focus and activation. Editing through accessibility actions
and a full TalkBack workflow need separate qualification.

With a custom window loop, create the device once with
`presentation = OPTICS_GFX_NATIVE_SURFACE_ANDROID`. Chain an
`optics_gfx_surface_native_desc` of that kind to the surface descriptor.
Pass a live `ANativeWindow *` in `handle_a` and leave `handle_b` null.
Create a canvas for that surface. Follow the
[frame lifecycle](https://github.com/formastack/optics/blob/main/docs/how-to/record-and-present-a-frame.md) and handle both acquire
and present results.

| Event or result | Action |
| --- | --- |
| Pause | Suspend frame production. Keep the window until the OS destroys it. |
| Window destruction | Stop submissions, join the presenter, wait for GPU work and release all canvas and surface references before returning. Keep the device and device resources. |
| New window | Create a new surface and canvas on the existing device. Invalidate prior damage. |
| `OPTICS_GFX_ERROR_TIMEOUT` | Retry frame acquisition later. For a zero-sized window, wait for the next size change. |
| `OPTICS_GFX_ERROR_SURFACE_LOST` | Resize the current surface when drawable and inspect the new surface info. |
| `OPTICS_GFX_ERROR_NATIVE_SURFACE_LOST` | Release the surface and recreate it for a valid native window. |
| `OPTICS_GFX_ERROR_DEVICE_LOST` | Stop using this device. Reinitialize the graphics context and rebuild its resources. |

Canvas pre-rotates the default window target. Custom GPU passes and damage
use physical buffer pixels. Use `optics_gfx_surface_transform` for upright
coordinates. The window layer supplies logical dimensions and the Android
density scale. For content insets, query `portico_window_android_content_rect`.
Shader binaries are embedded. Pass assets from `AAssetManager` as bytes to
the relevant API, for example `optics_text_register_font_family` for fonts.
The native host supports touch, hardware keys and text clipboard requests.
Touch contacts carry `PORTICO_WINDOW_POINTER_TOUCH` / `PORTICO_UI_POINTER_TOUCH`
modality so widgets suppress desktop hover and hover tooltips, and
`portico_ui_scroll_begin` supports direct touch drag and momentum fling
([ADR-0230](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0230-touch-modality-scroll-physics-and-android-host-integration.md)).
`portico_window_a11y_prefs_query()` reads Android `Configuration.fontScale`,
`Settings.Global.animator_duration_scale`, and
`Settings.Secure.high_text_contrast_enabled`.

To prevent automatic screen timeout while showing a timer or other
long-lived content, call `portico_window_android_set_keep_screen_on(true)`
on the resumed window thread. This sets the activity's
`AWINDOW_FLAG_KEEP_SCREEN_ON` without a wake lock. Pass `false` when the
content stops. Independently, `portico_window_android_set_immersive(true)`
asks PorticoActivity to hide system bars until a swipe temporarily reveals
them. Pass `false` to restore them. Pause clears both requests. Repeating
the desired values every frame is inexpensive and restores them on resume.
The Rust equivalents are `portico_window::android::set_keep_screen_on` and
`portico_window::android::set_immersive`.

For screens that already handle Escape, opt into
[Android Back](https://developer.android.com/guide/navigation/custom-back/predictive-back-gesture)
with `android:enableOnBackInvokedCallback="true"` on `PorticoActivity`.
Call `portico_window_android_set_back_as_escape(can_go_back)` or
`portico_window::android::set_back_as_escape(can_go_back)` from the window
thread. A committed Back action sends an Escape press and release through
the event callback and schedules a frame. Portico uses the
[default dispatcher priority](https://developer.android.com/reference/android/window/OnBackInvokedDispatcher)
so the keyboard can dismiss first. Pass `false` on the root screen to
restore system navigation. Repeating the same choice each frame is safe.
The bridge discards callbacks from earlier registrations after pause or
focus loss. Stock NativeActivity omits this bridge, the Java editor and
the virtual node provider.
See [ADR-0225](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0225-android-native-vulkan.md) and
[ADR-0230](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0230-touch-modality-scroll-physics-and-android-host-integration.md)
for the boundaries.
