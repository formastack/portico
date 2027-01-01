---
id: ADR-0005
title: "Physical scancodes, extended mouse buttons, and relative pointer lock"
status: accepted
date: 2027-01-01
scope: [window, ui, app, rust]
amends: [ADR-0002]
superseded_by: null
negative_knowledge: false
---

# 0005. Physical scancodes, extended mouse buttons, and relative pointer lock

- Status: Accepted
- Date: 2027-01-01
- Decider: Project maintainer
- Decision record: Authorized on 2027-01-01 during Agency/Portico/Optics local co-development to allow games and interactive hosts to run natively on Portico without an auxiliary windowing library.

## Context and problem statement

Portico's window layer (`portico-window`) previously exposed only layout-dependent
UI key ids (`PORTICO_WINDOW_KEY_*` and printable ASCII), three mouse buttons
(`LEFT`, `RIGHT`, `MIDDLE`), and absolute pointer coordinates. While sufficient
for desktop widgets, first-person games and layout-independent control schemes
need three additional platform-neutral capabilities at the L3 window boundary:

1. **Physical scancodes**: Controls such as `WASD`, `ShiftLeft`/`ControlLeft`,
   `PageUp`/`PageDown`, `Insert`, and numpad keys must identify physical key
   positions regardless of active keyboard layout or IME state, while preserving
   the existing folded UI key contract (`portico_window_input.keys`).
2. **Extended mouse buttons**: Standard 5-button mice expose `BACK` (X1/Side)
   and `FORWARD` (X2/Extra), widely used for navigation and secondary game
   bindings.
3. **Relative pointer lock**: First-person look and infinite drag interactions
   require compositor-backed pointer locking (`zwp_pointer_constraints_v1` +
   `zwp_relative_pointer_manager_v1` on Wayland, Raw Input + `ClipCursor` on
   Win32, `CGAssociateMouseAndMouseCursorPosition` on Cocoa) delivering
   unaccelerated relative deltas without clamping to window edges.

## Decision

Amend [ADR-0002](0002-renderer-independent-platform.md) to extend the L3 window
event and pointer contracts as follows:

- **Physical scancodes (`<portico/window/event.h>`)**: Add
  `portico_window_scancode` (`uint32_t` enum covering ANSI/ISO physical keys,
  distinct left/right modifiers, navigation, function keys, punctuation, and
  numpad) and embed `portico_window_scancode scancode` inside
  `portico_window_event_keyboard`. Native backends translate platform hardware
  codes via the pure, headlessly tested functions in `platform_keymap.h`.
  Modifier keys and non-ASCII/unmapped keys emit `PORTICO_WINDOW_EVENT_KEY`
  with `key = 0` and their physical `scancode` to the pre-fold `on_event` seam,
  while folding into `portico_window_input.keys` and `key_state` continues to
  filter on `key != 0` so widget semantics are unchanged.
- **Five mouse buttons**: Extend `portico_window_button` and
  `portico_ui_mouse_button` with `BACK = 3` and `FORWARD = 4`
  (`PORTICO_WINDOW_BUTTON_COUNT = PORTICO_UI_MOUSE_COUNT = 5`), preserving
  compile-time vocabulary agreement in `libs/app/src/app.c`.
- **Relative pointer lock & delta events**: Add
  `PORTICO_WINDOW_EVENT_POINTER_DELTA` (`portico_window_event_pointer_delta {
  float dx, dy; }`) to `<portico/window/event.h>` and
  `portico_window_set_pointer_lock(bool)` / `portico_window_pointer_locked()`
  to `<portico/window/cursor.h>`. Locking hides the cursor and streams raw
  relative deltas through the pre-fold event seam; focus loss, surface leave,
  seat removal, or teardown automatically releases the lock.
- **Rust bindings (`portico-window`)**: Expose `Scancode`, `MouseButton`,
  `KeyEvent` (both press and release edges with scancode), `ButtonEvent`,
  `pointer_delta`, `set_pointer_lock`, and `pointer_locked`.

## Alternatives and evidence

- *Keep physical keys and pointer lock in a separate game-only SDL wrapper*:
  Rejected because it forces downstream applications to link two window/event
  stacks and copy GPU frames across APIs.
- *Fold physical scancodes into `portico_window_input.keys`*: Rejected because
  the UI toolkit's 16-slot edge buffer and `key_state` bitset are scoped to
  layout-aware widget shortcuts; keeping physical events on the lossless
  `on_event` stream avoids overflowing widget queues and preserves all existing
  UI invariants.

## Consequences

- `portico_window_button`, `portico_ui_mouse_button`, and
  `portico_window_event_keyboard` change ABI; all consumers rebuild against
  Portico 0.0.3 headers.
- Wayland builds now scan `pointer-constraints-unstable-v1` and
  `relative-pointer-unstable-v1` from `wayland-protocols` (already required by
  Wayland builds); compositors that omit those globals simply return `false`
  from `portico_window_set_pointer_lock(true)`.

## References

- [ADR-0002](0002-renderer-independent-platform.md)
- [ADR index](index.md)
