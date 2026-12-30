---
id: ADR-0002
title: "Renderer-independent native services and presentation"
status: accepted
date: 2026-12-30
scope: [window, audio, gamepad, render, ui, app, platform, rust, android]
amends: [ADR-0001]
superseded_by: null
negative_knowledge: true
---

# 0002. Renderer-independent native services and presentation

- Status: Accepted
- Date: 2026-12-30
- Decider: Project maintainer
- Decision record: On 2026-12-30 the maintainer requested a reusable native platform layer for Wayland, Windows and Android, independent of Optics, and authorized a breaking implementation.

## Context and problem statement

A timer needs a durable database and a short notification sound. An engine
may own its renderer and still need input and controllers. The original
window package allocated a GPU device, even for hosts with another renderer.
Cargo also resolved Optics before building the platform packages.

## Decision

Amend the dependency, workspace and handle transfer clauses of
[ADR-0001](0001-native-application-framework.md#decision). The
[build graph](../../libs/meson.build) separates native services from
the optional graphics stack.

- Window owns native handles, OS callbacks, event ordering, input, timing,
  accessibility transport and worker lifetime. Linux uses Wayland only.
  Raw hosts borrow handles and supply buffer commits. The worker stops
  before detach. A successful attachment has exactly one matching detach.
- Audio owns PCM output and its bounded queue. Gamepad owns discovery,
  input mapping and sampled state. Each has its own open and close lifetime.
  Android forwards controller input before ordinary key and touch processing.
- Render adapts a native target to Optics. It owns device and surface
  references, frame packets, display lists, replay, readback and recovery
  status translation. Window brackets the actual commit with the matching
  geometry and configure acknowledgement. Android can replace a native
  surface while the device and application remain alive.
- UI remains headless. App connects UI to render and window. Applications
  own business state, data formats, document permissions, audio policy and
  mappings from controls to actions. Private storage paths remain usable
  before any surface or audio device exists.
- The root Rust workspace resolves only platform packages. The graphics
  workspace under `crates/` shares those packages and pins Optics separately.

## Alternatives and evidence

A single optional feature in the window library would give the same C
package two different public type systems. A global application object
would force independent audio and controller users into the window loop.
A plain native-handle getter would leave Wayland configure order and
Android teardown to every renderer. Keep the synchronous attach, frame
and detach API small and expose a separate
[presenter contract](../../libs/window/include/portico/window/presentation.h)
for asynchronous engines.

The [native Wayland test](../../libs/window/tests/wayland/test_native_window.c)
commits shared memory without a graphics dependency. The
[render integration tests](../../libs/render/tests/meson.build) cover
snapshot exchange, configure order, acquisition failures and damage.
The [install checks](../../tests/project/test_install_plan.py) verify the
actual graph. Device operation still requires target-specific validation.

## Consequences

Portico 0.0.138 breaks the window ABI. Rebuild all consumers together.
Canvas applications use `portico_render_run`. Raw applications use
`portico_window_run`. Headless input stays in window and pixel readback
moves to render. The graphics packages still require Optics 0.0.137.
Keep both lockfiles and both build profiles under test.
