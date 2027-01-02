---
id: ADR-0008
title: "Framework-application boundary: mechanism primitives, native host contracts, and renderer-independent frame policy"
status: accepted
date: 2027-01-02
scope: [window, render, ui, app, rust]
amends: [ADR-0002]
superseded_by: null
negative_knowledge: true
---

# 0008. Framework-application boundary: mechanism primitives, native host contracts, and renderer-independent frame policy

- Status: Accepted
- Date: 2027-01-02
- Decider: Project maintainer
- Decision record: Accepted on 2027-01-02 after a full boundary audit between Portico and its downstream desktop application Wavora.

## Context and problem statement

Real-world desktop adoption surfaced six boundary leaks between Portico and
upper-layer applications with independent design systems and OS integrations:

1. **Renderer concepts leaking into `portico-window`**:
   `portico_window_record_mark_static()` and
   `portico_window_request_frame_skip_render()` embedded `portico-render`
   recording/swapchain terminology into `portico-window` as two mutually
   exclusive boolean functions with prose-documented precedence rules.
2. **Incomplete cross-platform desktop host contracts**:
   - `cfg->app_id` was applied on Wayland (`xdg_toplevel_set_app_id`) but
     silently ignored on Win32, forcing applications to invoke
     `SetCurrentProcessExplicitAppUserModelID` directly.
   - `portico-app` did not expose the borrowed native window surface handle
     (`HWND` / `wl_surface` / `ANativeWindow` / `CAMetalLayer`), forcing Win32
     integrations such as SMTC to poll `GetActiveWindow()` and rely on
     undocumented Win32 COM STA thread assumptions.
   - `portico_window_file_uri_to_path` decoded only POSIX paths, leaving
     `/C:/...` on Windows (forcing even `win32/file_dialog.c` to patch its own
     decoder output and causing downstream Windows path bugs).
3. **Missing orthogonal `portico-ui` primitives for custom design systems**:
   - `portico_ui_scroll_opts.autohide` was unused while no per-container way
     existed to hide scrollbars, forcing apps to mutate global
     `theme.scrollbar_width = 0.0001`.
   - `portico_ui_slider` always emitted default skin geometry with theme
     `slider_knob_size`, forcing custom-styled sliders to mask the default
     slider behind an opaque backdrop rectangle and hardcode internal knob
     dimensions.
   - `portico_ui_image` hashed a truncated 32-bit pointer with no caller
     revision field (unlike `portico_ui_viewport`), forcing apps to churn node
     IDs on texture replacement to avoid stale `cached_dl` reuse.
   - No direct query existed for the focused widget's semantic role, forcing
     apps to maintain ad-hoc thread-local latches to prevent global shortcuts
     from colliding with focused sliders or text inputs.
4. **Incomplete safe Rust bindings and missing runtime ABI verification**:
   - `Frame` lacked safe wrappers for `clear_focus`, `is_focused`, `text_scale`,
     `place_hovered`, and `focused_role`.
   - `Ui::with_device` and `Snapshot::submit` required raw pointers and `unsafe`
     despite C retaining `optics_gfx_device` and `optics_gfx::CanvasCommands`
     statically proving an active canvas session.
   - Every downstream Rust application had to hand-roll ~70 lines of runtime
     C-library ABI version verification.

## Decision

Amend [ADR-0002](0002-renderer-independent-platform.md#decision) with the
following contracts and clean breaks:

### 1. Mechanism over policy (application autonomy)

Portico enforces cross-boundary invariants (ownership, lifetimes, thread
affinity, zero-alloc steady state, ABI lockstep) and provides composable,
orthogonal primitives. High-level compositions in `<portico/ui/patterns.h>` are
strictly opt-in conveniences and must never gate core widget, layout, focus, or
rendering capabilities.

### 2. Renderer-independent frame policy (`<portico/window/loop.h>`)

Retire `portico_window_record_mark_static()` and
`portico_window_request_frame_skip_render()`. Replace them with one typed enum
and setter in `portico-window`:

```c
typedef enum portico_window_frame_policy : uint32_t {
    PORTICO_WINDOW_FRAME_PRESENT = 0,
    PORTICO_WINDOW_FRAME_SKIP = 1,
    PORTICO_WINDOW_FRAME_STATIC = 2,
} portico_window_frame_policy;

PORTICO_WINDOW_API void portico_window_set_frame_policy(portico_window_frame_policy policy);
```

Expose `portico_window::FramePolicy::{Present, Skip, Static}` and
`portico_window::set_frame_policy(policy)` in Rust. Mutual exclusivity is
enforced by the type system; window-layer APIs remain free of renderer/swapchain
terminology.

### 3. Native host contracts (`<portico/window/state.h>`, `uri.c`, Win32)

- **Cross-platform `app_id`**: On Win32, `portico_window_run_win32` applies a
  non-empty `cfg->app_id` via `SetCurrentProcessExplicitAppUserModelID` before
  window creation.
- **Borrowed native surface query**: Add
  `[[nodiscard]] PORTICO_WINDOW_API bool portico_window_get_native_surface(portico_window_surface *out)`
  (thread-affine to the window loop; returns `false` when headless, inactive,
  or detached). Expose safe `portico_window::native_surface() -> Option<NativeSurface>`
  and `StartHost::native_surface()`.
- **Documented Win32 COM STA contract**: `portico_window_run` initializes a
  single-threaded COM/OLE apartment (`OleInitialize`) on the window main thread
  before `attach`/`start` and uninitializes it after `detach`/`stop`, allowing
  applications to attach WinRT/COM services (such as SMTC) on that thread
  against an explicit contract.
- **Cross-platform `file://` URI decoding**: `portico_window_file_uri_to_path`
  decodes RFC 8089 local `file://` URIs to native OS filesystem paths on every
  platform (on Windows, strips the leading `/` before `<drive>:` and normalizes
  `/` to `\`; rejects remote authorities). Remove the duplicate workaround in
  `win32/file_dialog.c`.

### 4. Orthogonal `portico-ui` primitives (`<portico/ui.h>`)

- **Per-container scrollbar policy**: Replace the unused
  `portico_ui_scroll_opts.autohide` boolean with
  `portico_ui_scrollbar_policy scrollbar` (`THEME = 0`, `ALWAYS = 1`,
  `AUTO = 2`, `HIDDEN = 3`). `HIDDEN` suppresses gutter reservation, scrollbar
  emission, fade-timer wakeups, and thumb/track hit testing for that scroll
  container only. Expose `ScrollbarPolicy` and `ScrollBuilder::scrollbar(...)`.
- **Custom-painted slider mechanism**: Add `float knob_size` (`0` = theme
  default, `> 0` = explicit handle extent in logical px, `< 0` = zero inset /
  edge-to-edge) and `bool custom_paint` to `portico_ui_slider_opts`. When
  `custom_paint` is true, the slider runs full layout, pointer capture, drag
  travel math, keyboard stepping, focus, hover/active motion, feedback, and
  `ROLE_SLIDER` semantics while suppressing default skin draw commands. Expose
  on `SliderOpts` and add `Frame::slider_response`.
- **Image content revision & 64-bit identity hash**: Add `uint64_t revision` to
  `portico_ui_image_opts` (matching `portico_ui_viewport_opts.revision`).
  Non-zero revisions key command hashing directly; `0` falls back to full 64-bit
  pointer identity instead of 32-bit truncation. Expose `ImageBuilder::revision`.
- **Focused role query**: Add
  `[[nodiscard]] PORTICO_UI_API portico_ui_role portico_ui_focused_role(const portico_ui *ui)`
  returning the semantic role of the currently focused node (or
  `PORTICO_UI_ROLE_NONE`).

### 5. Complete safe Rust bindings & built-in ABI verification

- Add `Frame::clear_focus`, `Frame::is_focused`, `Frame::text_scale`,
  `Frame::place_hovered`, `Frame::focused_role`, and `UiContext::focused_role`.
- Upgrade `Ui::with_device(&optics_gfx::Device)` and
  `Snapshot::submit(&optics_gfx::CanvasCommands<'_>)` to safe Rust APIs.
- Add `portico_app::verify_abi() -> Result<(), AbiMismatch>` checking
  `libportico_app`, `libportico_window`, `libportico_ui`, `libportico_render`,
  and `liboptics_gfx` against their compiled header versions, and invoke it
  automatically at the start of `Application::run` (`RunError::AbiMismatch`).
- Add `portico_build::relay_deps(&[&str], bool)` so downstream Rust crates
  relay Portico runtime search paths through `portico-build` without reaching
  into `optics-build`.

## Alternatives and evidence

- *Keep compatibility shims for `record_mark_static` / `autohide` / raw pointer
  `Ui::with_device`*: Rejected per Portico's pre-1.0 clean-break policy
  (`docs/dev/standards/architecture.md`): duplicate surfaces invite drift and
  stale workarounds.
- *Add 10+ tooltip choreography knobs to `portico_ui_theme`*: Rejected per KISS
  and Mechanism-over-Policy. Product-specific tooltip timing/warm-window rules
  belong in upper layers using `PlaceOpts::tooltip` and
  `portico_window_schedule_wake_ms`.
- *Push GStreamer audio pipelines or user media directories into Portico*:
  Rejected. `portico-audio` remains a minimal zero-dependency PCM output and
  `portico-platform` remains scoped to private app config/data/cache roots.

## Consequences

- Breaking pre-1.0 C and Rust API cleanup across `portico-window`, `portico-ui`,
  and `portico-app`.
- Downstream applications with custom design systems and desktop integrations
  operate cleanly with zero `unsafe` UI FFI, zero opaque-backdrop widget hacks,
  zero `0.0001` theme hacks, and zero Win32 window-guessing heuristics.

## References

- [ADR-0002](0002-renderer-independent-platform.md)
- [ADR-0007](0007-client-caption-regions.md)
- [Thread safety](../reference/thread-safety.md)
- [ADR index](index.md)
