---
id: ADR-0004
title: "Keep drag negotiation in window and drop targeting in UI"
status: draft
date: 2026-12-30
scope: [window, ui, app, rust]
amends: []
superseded_by: null
negative_knowledge: true
---

# 0004. Keep drag negotiation in window and drop targeting in UI

- Status: Draft
- Date: 2026-12-30
- Decider: Pending
- Decision record: Pending

## Context and problem statement

The [inherited drag design](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0086-cross-platform-drag-and-drop-subsystem.md)
assigned native negotiation to the window and target selection to UI.
In practice desktop sources offered both copy and move and always reported
copy. A move-only Wayland source could therefore send data to a copy-only
target. The host also delivered the text to the clipboard paste handler,
which could insert it into an unrelated focused editor. A successful move
can cause a source to delete its original data. Reporting the right result
requires an explicit boundary between native completion and UI delivery.

## Decision

- The [window](../../libs/window/include/portico/window/dnd.h) maps each
  source mask to supported native operations. The session owns its callbacks
  and any copy of borrowed data needed after start. A successful completion
  reports one permitted, final action. Cancellation and unresolved actions
  cannot authorize a move. Wayland sources require action negotiation (v3).
- Desktop text and file targets copy data. A host must register a drop
  callback to receive it. Clipboard paste and spatial drop are independent
  deliveries. The window does not know which widget will consume the data,
  or whether an application has durably imported it.
- The [UI](../../libs/ui/src/input/dnd.c) attempts native initiation once per
  press, tests the saved position against the visible target, and exposes
  a single copy to interested consumers. The [application bridge](../../libs/app/src/app.c)
  checks matching action values at compile time. Neither library introduces
  a dependency from UI on window. Applications needing completion handling
  for a move must use the window callbacks.
- Bindings may query the staged byte count before consuming a drop. Retain
  the bounded incoming buffer and borrow outgoing text during the start
  callback. The UI has no second outgoing staging buffer.

## Alternatives and evidence

Forwarding native bitmasks directly would interpret Wayland ASK as LINK.
Treating a widget's allowed mask as the result would report several actions
for a single drop. Offering MOVE to incoming sources would require a
separate application acknowledgement before native completion.

Separate Wayland clients on a private River display reproduced both a
move-only source accepted as copy and a successful move reported as copy.
The revised clients exercised copy, rejected move, successful move and
successive drags. Automated tests cover [native mappings](../../libs/window/tests/test_drag_actions.c),
[delivery isolation](../../libs/window/tests/wayland/test_wayland_transfer.c),
[UI targeting](../../libs/ui/tests/input/test_dnd.c) and
[long Rust payloads](../../crates/portico-ui/tests/identity_and_diagnostics.rs).
Windows and macOS still require native desktop checks.

## Consequences

Existing hosts that handled drops through paste must register a drop
handler. Remove the unused preview rectangle from the source descriptor
and rebuild consumers. The copy-only destination contract deliberately
excludes destructive imports. It does not change clipboard requests or
require a native window for headless UI.

## References

- [Migration guide](../../README.md#migrate-an-existing-client)
- [Drag and drop API](../reference/api.md#drag-and-drop)
- [Desktop release checks](../dev/guides/release.md#native-services)
