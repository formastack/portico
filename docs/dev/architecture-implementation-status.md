# Portico implementation evidence

| Capability | What exists now | Test |
|---|---|---|
| Native event loop | A custom renderer borrows native handles, commits buffers and receives lifecycle events without Optics. | [Wayland shared memory](../../libs/window/tests/wayland/test_native_window.c), [headless input](../../libs/window/tests/test_native_headless.c) |
| PCM playback | An independent output stream consumes a bounded queue of mono or stereo frames. | [Queue](../../libs/audio/tests/test_audio_queue.c), [PipeWire stream](../../libs/audio/tests/test_audio_pipewire.c) |
| Controllers | Poll connected devices and read button and axis state. | [Connections](../../libs/gamepad/tests/test_gamepad.c), [Linux events](../../libs/gamepad/tests/test_evdev.c) |
| Optics adapter | The adapter translates frame results and owns the display lists and snapshots used to draw a frame. | [Render tests](../../libs/render/tests/meson.build) |
| Navigation | `portico_ui_nav_begin/end/push/replace/back/forward` with focus save/restore, bounded history, edge-triggered change (ADR-0188); `out_reachable` reports the routes the history can still reach, and the widget gallery disposes its controls-page icon once that page is not listed (ADR-0198) | `libs/ui/tests/patterns/test_nav.c` |
| Paragraph layout (stages 1–3) | `uax14.c` + `optics_text_paragraph_layout` + line-aware caret queries; label and textedit are consumers (ASCII wrapper and textedit line helpers deleted); soft-wrapped editing, ellipsis truncation, justification with per-gap runs and `portico_ui_text_line.height/baseline` come from the engine (ADR-0186) | `Optics libs/text/tests/test_uax14.c`, `test_text_paragraph.c`; `libs/ui/tests/widgets/test_textedit.c`, `test_text_containment`, `test_zero_alloc` |
| Introspection | `portico_ui_get_stats` (mid-build damage count is the last end's; includes `focused_id`, `active_id`, text atlas stats), `portico_ui_node_at`, `_child_count`, `_band`, `_paint_rect`, `_semantics`, `_style` (opt-in probe) (ADR-0189/0195) | `libs/ui/tests/test_devtools.c` |
| DevTools | `<portico/ui/devtools.h>`, `portico_ui_devtools`, `portico_ui_devtools_paint_overlay`, four panels (Elements, Rendering, Frame, Input & A11y), zero-damage visual overlays, Meson `-Ddevtools` compile-time gate, `portico_app_opts.devtools` (`OFF`/`ENV`/`ON`) + `Ctrl+Shift+I` / `Cmd+Option+I` (ADR-0195) | `libs/ui/tests/test_devtools.c`, `libs/app/tests/test_host_binding.c`; static Elements panel joins `libs/ui/tests/test_zero_alloc.c` |
| Announcement channel | `portico_ui_announce` / `take`, app sink, nav route titles (ADR-0191) | `libs/ui/tests/a11y/test_announce.c`, `test_nav.c` |
| Present timing (stage 1) | `surface_info.present_mode`; pacer names its clock; one monotonic clock `portico_window_now_ns` for every backend and the app shell (ADR-0187) | `Optics libs/gfx/tests/canvas/test_offscreen.c`, `libs/window/tests/frame/test_display_pacer.c`, `libs/window/tests/test_clock.c` |
| Capability truth | `PORTICO_WINDOW_CAP_A11Y` is the linked bridge's answer, not a table literal (ADR-0191) | `libs/window/tests/test_capability.c` |
| Platform conformance | Wayland (headless `sway` + Lavapipe) and Win32 (real window + D3D12 WARP) Conforms-tier lanes with native input injection and `PORTICO_WINDOW_CAPTURE` pixel verification (ADR-0202) | `libs/render/tests/test_window_conformance.c` |
| Identity & frame diagnostics | Explicit widget identity rules, typed frame diagnostics, and C/Rust binding parity (ADR-0203) | `libs/ui/tests/test_devtools.c`, `crates/portico-ui` |
| Styled text spans | `portico_ui_label_opts.spans` for multi-span styled paragraphs in C and Rust, including `strikethrough`, zero-allocation `interactive` span hit-testing (`out_hovered_span`/`out_clicked_span`, `SpanHit`), `line_gap`, and container-width reflow (ADR-0204) | `libs/ui/tests/style/test_rich_label.c`, `crates/portico-ui` |
| Swapchain damage | Presenters use one gfx ledger and the WSI owns swapchain damage ([ADR-0205](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0205-window-presenters-record-damage-in-the-gfx-ledger.md)) | `libs/render/tests/frame/test_present_damage.c`, `library_purity` |
| Pointer images | The window selector resolves host pins and UI hints. Dedicated Wayland cursor surfaces own their image updates ([ADR-0217](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0217-wayland-cursor-surface-damage.md)) | `libs/window/tests/input/test_cursor.c`, `libs/window/tests/wayland/test_wayland_cursor.c`, `library_purity` |
| Linux desktop preferences | The Settings portal supplies startup values and typed changes. Theme and accessibility subscriptions share one watcher with independent lifetimes. | [Private D-Bus peer](../../libs/window/tests/test_portal_settings.c), [startup fallback](../../libs/window/tests/test_theme.c) |
| Window controls | C and Rust hosts read the applied frame owner and available controls. Wayland batches role changes until surface configure and pairs each acknowledgement with the frame being presented ([ADR-0218](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0218-configured-window-frame-ownership.md)) | `libs/window/tests/wayland/test_wayland_toplevel.c`, `window_conformance`, `wayland_client_frame`, `wayland_configure_order` |
| Custom font registration | `portico_ui_register_font_family` / `portico_ui_unregister_font_family` and `optics_text_register_font_family` / `optics_text_unregister_font_family` generational custom font families with ordered fallback chains and lifecycle reclamation across C and Rust (ADR-0208, [ADR-0228](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0228-custom-font-fallback-chains-and-unregistration.md)) | `Optics libs/text/tests/test_text_lifecycle.c`, `crates/portico-ui/tests/custom_fonts.rs` |
| Wayland presentation diagnostics | The pacer uses compositor refresh feedback. The optional trace records the presentation clock, timestamp, sequence and flags. | `libs/window/tests/wayland/test_wayland_pace_trace.c`, `wayland_pace_collector_selftest` |
| Android NativeActivity & services | arm64-v8a API 33+ Vulkan backend, `PorticoActivity` Java IME and virtual accessibility provider, JNI `a11y_prefs`, and Rust `portico_window::android` bindings ([ADR-0225](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0225-android-native-vulkan.md), [ADR-0230](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0230-touch-modality-scroll-physics-and-android-host-integration.md)) | `android_tooling`, `tools/android/check_sdk.py`, [Android qualification](guides/android-qualification.md) |
| Cascading popup menus | Multi-level popup menus (up to 16 levels) in one transient open-set with keyboard and pointer navigation ([ADR-0227](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0227-cascading-popup-menus.md)) | `libs/ui/tests/patterns/test_menu.c` |
| Unified tooltips & placement physics | Single-tree `PORTICO_UI_BAND_TOOLTIP` realization, `PORTICO_UI_PLACE_TOOLTIP` / `PORTICO_UI_PLACE_BACKDROP` solving, default hit-transparency, presented-state damage baseline, and `PORTICO_UI_BAND_MODAL` focus trapping ([ADR-0229](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0229-unified-single-tree-tooltips-and-placement-physics.md)) | `libs/ui/tests/widgets/test_tooltip.c`, `test_place.c`, `test_place_bands.c`, `test_zero_alloc.c`, `crates/portico-ui/tests/smoke.rs` |
| Pointer modality & touch scroll | `MOUSE`/`TOUCH`/`PEN` modality across `window`/`ui`/`app`/Rust, hover and tooltip suppression on touch, direct touch drag with dominant-axis slop, nested axis claiming, and momentum fling ([ADR-0230](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0230-touch-modality-scroll-physics-and-android-host-integration.md)) | `libs/window/tests/input/test_platform_input.c`, `libs/ui/tests/widgets/test_scroll.c`, `libs/ui/tests/widgets/test_tooltip.c` |
| Image fitting & button ellipsis | `portico_ui_image_fit` (`FILL`/`CONTAIN`/`COVER`), aspect-ratio sizing, safe Rust `Frame::picture` (`ImageBuilder`), and `portico_ui_button_opts.overflow` (`ButtonBuilder::ellipsis`) | `libs/ui/tests/render/test_text_containment.c`, `libs/ui/tests/render/test_ui_gpu_render.c`, `crates/portico-ui` |

## Resource ownership and outstanding verification

- **Semantic interaction feedback seam** (ADR-0213): `portico_ui_emit_feedback`,
  `portico_ui_take_feedback`, `portico_ui_stats.pending_feedback`,
  `portico_app_opts.feedback`, and Rust `FeedbackEvent` / `Ui::take_feedback` /
  `on_feedback` publish a bounded, zero-alloc interaction feedback ring for
  host-owned audio or haptic engines without pulling audio/haptic drivers into
  the core stack. Built-in widgets emit semantic events; host sinks are
  application-owned. Tests: `libs/ui/tests/input/test_feedback.c`,
  `libs/app/tests/test_host_binding.c` (`test_feedback_sink`), and
  `crates/portico-app/tests/headless_e2e.rs`
  (`headless_app_delivers_semantic_feedback_events`).

- **Retained-state destructor** (ADR-0198): `portico_ui_node_state(n, bytes,
  release)` runs `release` exactly once before the bytes are freed, at reap or
  `portico_ui_release`. Every built-in widget's state is plain data and passes
  `nullptr`, so only custom widgets that own resources call it with a
  destructor. Tests: `libs/ui/tests/store/test_store.c` (`test_state_release`) and the
  store model, `libs/ui/tests/store/store_model.h`, which also drives the fuzz harness.

- **Native transient surfaces** (ADR-0190 §4): no `wl_subsurface`, no layered
  window, no child `NSWindow`. Every overlay stays an in-surface layer.
- **UIA / NSAccessibility** (ADR-0191 §4): both transports are **implemented**
  — `src/win32/a11y.c` (UIA fragment root answered from `WM_GETOBJECT`, with
  Invoke/Toggle/ExpandCollapse/SelectionItem/Value patterns and
  `SetFocus` → `host.a11y_focus`) and `src/cocoa/a11y.m` (an
  `NSAccessibilityElement` graph rebuilt from the walk, `AXPress` →
  `host.a11y_activate`). **Neither is behaviourally validated yet**, which is
  the remaining gate, and both are marked so in their file headers:
  - Windows CI builds with MSYS2 CLANG64 and UCRT64. It still needs
    Narrator/NVDA tests on hardware.
  - A [previous macOS build](cross-platform.md#support-tiers) compiled the
    Cocoa transport. [macOS CI](guides/testing.md#macos-verification-status)
    requires manual approval. VoiceOver tests on hardware remain open.

  The shared mapping in `a11y_util.c` has unit tests for affordances, UIA
  control types and AX roles. Android also ships a virtual accessibility node
  provider (`libs/window/src/android/accessibility.c`) and JNI `a11y_prefs`
  (`libs/window/src/android/a11y_prefs.c`); full TalkBack workflows require
  separate device qualification. The platform transports need separate checks.
- **Live-region platform transport** (ADR-0191 §4, still open): the **channel**
  is landed and tested; AT-SPI `Announcement`, UIA `NotificationEvent` and Cocoa
  `NSAccessibilityAnnouncementRequested` are gated on verifying the signal shape
  against a real a11y bus. The ui role vocabulary is complete — every
  `portico_ui_role` and every `PORTICO_UI_A11Y_*` state bit has a producer and an
  AT-SPI number — so those transports map it 1:1 with no vocabulary work left.

---
