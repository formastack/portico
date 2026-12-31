# Platform support and backend boundaries

Portico owns native windows, event delivery, display pacing and the
application shell. Window, audio and controller services work independently
of a graphics SDK. When applications use the optional render adapter, it
passes native handles to Optics for rendering and presentation. The UI
toolkit uses Optics graphics and text and can run without a native window.

| Target | Portico host | Optional Optics backend | Important integration checks |
| --- | --- | --- | --- |
| Linux | Wayland | Vulkan | Configure order, fractional scaling, pointer and keyboard focus, portal handling |
| Windows | Win32 | Direct3D 12 | DPI changes, input, swapchain pacing and accessibility |
| macOS | Cocoa | Metal 4 | Display link, backing scale, input methods and accessibility |
| Android | NativeActivity with optional Java services | Vulkan | Surface loss, rotation, activity recreation, touch, editor and accessibility |

The [window build](../../libs/window/meson.build) selects one backend at
compile time. A Linux build missing Wayland client, cursor or xkbcommon
dependencies reports `none` from `portico_window_backend_name()`. Headless
tests remain available. A native window run cannot succeed in that build.

The default native service targets are Linux, Windows and Android.
Cocoa remains a window backend. The independent audio and gamepad packages
currently target the three primary systems.

| Service | Linux | Windows | Android |
| --- | --- | --- | --- |
| PCM output | PipeWire | WASAPI | AAudio |
| Controllers | evdev with device access | XInput | Android input forwarded by the glue looper |
| Private files | XDG directories | Windows application directories | Activity files and cache directories |

## Android

The [experimental Android host](../how-to/run-on-android.md) targets
arm64-v8a and API 33 or later. Android can destroy the native window
without terminating the Activity or process. Portico releases resources
for the surface before acknowledging destruction. The application decides
how to recover persistent state and what work should continue without UI.

The full host uses `org.portico.window.PorticoActivity` for input methods,
insets and accessibility. The Rust entry point is available through
`portico-android`. Native application code can instead use the lower-level
`portico_window::android` binding. Cross-compilation validates build and
packaging contracts. Lifecycle and pixel checks require a
[device run](guides/android-qualification.md).

## Support tiers

Record the tested revision, operating system, hardware, backend and
commands alongside results. Use the following evidence levels when
describing support.

| Level | Required evidence |
| --- | --- |
| Builds | Native compilation, CPU tests, public API scenarios and tree checks |
| Renders | Builds evidence plus GPU integration tests with a required device |
| Conforms | Rendering evidence plus a live native window, event delivery and captured output |

An absent driver or skipped scenario leaves the corresponding behaviour
unverified. A private headless compositor tests the protocol path but
cannot establish physical display pacing. See
[cross-platform verification](guides/testing.md#cross-platform-verification).
[macOS CI](guides/testing.md#macos-verification-status) requires the
repository owner's explicit approval for each manual run.

## Thin backends

Translate OS events into the shared
[event interface](../../libs/window/include/portico/window/event.h) before
folding them into frame input. Keep native focus bookkeeping, protocol
serials, cursor objects and surface lifetime inside the backend. Shared
window code handles key mapping, UTF-8 input and frame scheduling. The
render adapter owns the mailbox for immutable frame packets. UI owns
widget interaction. The app shell connects UI to the render adapter.

## Platform requirements

For a desktop build, see [setup](guides/setup.md). Linux live theme
watching, file dialogs and AT-SPI need libsystemd and the corresponding
runtime services. Primary selection, tablet-tool input and activation
tokens depend on compositor protocols. On macOS the current Optics
backend requires macOS 26 and the Metal 4 SDK.

## Consistency invariants

- The window thread owns window operations and frame requests. Foreign
  threads use `portico_window_post_to_main_thread` or `Application::post`.
- The event hook runs before input folding. Close, resize, scale, focus,
  resume and pause events carry the undroppable flag.
- IME composition, caret geometry and surrounding text use the shared
  [host contract](../../libs/window/include/portico/window/host.h).
  Preserve UTF-8 boundaries when limiting text length.
- Mouse, pen and direct touch retain their modality through the host.
  Nested scroll claims, gesture slop and fling behaviour belong to UI.
- On surface teardown, stop publishing frames and retire outstanding
  work before releasing native resources.

## Current platform feature gaps

Query [window capabilities](../../libs/window/include/portico/window/capability.h)
for compiled support, then handle service and permission failures at the
call site. Wayland negotiates decorations per window. Android lacks the
desktop file-dialog and drag-and-drop contracts. Applications own document
grants and navigation, including Android system-back interception.
