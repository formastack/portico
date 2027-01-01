---
id: ADR-0006
title: "Audio pause control, gamepad haptics/metadata, and safe portico-render Rust crate"
status: accepted
date: 2027-01-01
scope: [audio, gamepad, render, rust]
amends: [ADR-0002]
superseded_by: null
negative_knowledge: false
---

# 0006. Audio pause control, gamepad haptics/metadata, and safe portico-render Rust crate

- Status: Accepted
- Date: 2027-01-01
- Decider: Project maintainer
- Decision record: Authorized on 2027-01-01 during Agency/Portico/Optics local co-development to complete Portico's native game host capabilities.

## Context and problem statement

Interactive applications and game hosts built on Portico require three
foundational capabilities across audio, gamepad, and render layers:

1. **Stream pause without device teardown (`portico-audio`)**: Pausing a game on
   focus loss or menu open must silence playback cleanly without dropping the
   native PipeWire/WASAPI/AAudio route. On PipeWire, transitioning the native
   stream to `PW_STREAM_STATE_PAUSED` is indistinguishable from external route
   suspension (`audio_disconnect`).
2. **Controller identification & rumble (`portico-gamepad`)**: Games need
   vendor/family metadata (Xbox, PlayStation, Nintendo, Generic) for accurate
   button glyphs and dual-motor haptic feedback (`FF_RUMBLE` / `XInputSetState`).
3. **Safe Rust render adapter (`crates/portico-render`)**: Portico shipped
   `libportico_render` and `portico-render-sys`, plus `portico-app` (which
   requires `portico-ui`), leaving a gap for Rust engines and games that want
   Portico's Optics presentation loop (`portico_render_run` with `prepare` /
   `record` hooks and `portico_render_headless`) without pulling in `portico-ui`
   or writing unsafe FFI.

## Decision

Amend [ADR-0002](0002-renderer-independent-platform.md) as follows:

- **Lock-free stream pause (`<portico/audio.h>`)**: Add
  `portico_audio_output_set_paused(out, bool)` and
  `portico_audio_output_is_paused(out, bool *)`. Pause state is stored in a
  lock-free atomic read by `audio_render()`, which outputs silence without
  advancing the ring-buffer read cursor while paused. Expose `set_paused` and
  `is_paused` on `portico_audio::OutputStream`.
- **Gamepad metadata & dual-motor rumble (`<portico/gamepad.h>`)**: Add
  `portico_gamepad_kind`, `portico_gamepad_info`,
  `portico_gamepad_get_info(manager, id, &info)`,
  `portico_gamepad_rumble_opts`, and `portico_gamepad_rumble(manager, &opts)`.
  On Linux evdev, attempt `O_RDWR` (falling back seamlessly to `O_RDONLY` when
  write permission is absent), query `EVIOCGNAME` / `EVIOCGID` / `EV_FF`, and
  drive `FF_RUMBLE` effects; on Windows, drive `XInputSetState`; on Android,
  report `has_rumble = false`. Expose safe `ControllerKind`, `ControllerInfo`,
  `Gamepads::info`, and `Gamepads::rumble` in `portico-gamepad`.
- **Safe `portico-render` Rust crate (`crates/portico-render`)**: Add
  `portico-render` to the graphics workspace (`crates/Cargo.toml`), providing
  safe, callback-scoped wrappers (`RenderBuilder`, `PrepareHost`, `RecordHost`,
  `StartHost`, `HeadlessRender`) around `portico_render_run` and
  `portico_render_headless_*`. Consumers can remain `#![forbid(unsafe_code)]`
  while rendering directly onto Optics swapchain frames inside `prepare` or
  headless GPU/CPU offscreen surfaces.

## Alternatives and evidence

- *Pause PipeWire natively via `pw_stream_set_active(false)`*: Rejected because
  PipeWire's `state_changed` callback maps `STREAMING -> PAUSED` to
  `audio_disconnect` to detect route loss; lock-free silence in `audio_render()`
  is atomic, instant, glitch-free, and identical across all audio backends.
- *Expose `prepare` only via `portico-app`*: Rejected because engines that
  manage their own HUD/canvas do not depend on `portico-ui` and should sit on
  `portico-render` directly per ADR-0002's layered graph.

## Consequences

- `portico-audio` and `portico-gamepad` remain independent of Optics and windowing.
- `crates/portico-render` resides in the graphics workspace alongside
  `portico-render-sys` and `portico-app`, keeping the root platform workspace
  Optics-free.

## References

- [ADR-0002](0002-renderer-independent-platform.md)
- [ADR-0003](0003-graphics-sdk-pairing.md)
- [ADR index](index.md)
