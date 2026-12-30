---
id: ADR-0001
title: "Portico as a sibling native application framework"
status: accepted
date: 2026-12-30
scope: [window, ui, app, platform, rust, android]
amends: []
superseded_by: null
negative_knowledge: true
---

# 0001. Portico as a sibling native application framework

- Status: Accepted
- Date: 2026-12-30
- Decider: Project maintainer
- Decision record: On 2026-12-30 the maintainer requested a separate Portico project beside Optics, with native UI, window backends and Rust bindings.

## Context and problem statement

Interactive clients have different host requirements. A window can show
Canvas without a widget toolkit. A UI context can run without a display.
An application may need private storage before the first frame or while
there is no native surface. A game can supply its own window system.

## Decision

Use a separate source tree, package namespace, build and Cargo workspace.
The [native libraries](../../libs/meson.build) use public Optics interfaces.
Pin the pre-1.0 Optics ABI explicitly. Keep the application shell as the
only C library joining UI to window. Maintain corresponding safe Rust and
raw bindings, re-exporting shared graphics types from their original owner.

Window owns native window resources, OS events, frame pacing and the
presentation worker. It passes native handles to Optics and waits for
work to retire before releasing them. Optics owns the swapchain and GPU
synchronization. UI owns interaction and semantic state. The application
chooses navigation and durable state. A platform directory value is
usable without loading the renderer. Android entry glue owns the binding
for the lifetime of one native application loop.

## Alternatives and evidence

Routing all services through a global application or renderer would
couple storage to display setup. Repeating JNI startup in each application
would duplicate unsafe ownership rules. Keep the entry point reusable and
introduce capabilities with explicit contracts as they are needed.
Private application directories can use ordinary paths. User-selected
documents, notification permissions and alarm delivery have different
ownership and failure modes. Do not model them as file paths or a single
capability bit.

## Consequences

Consumers must migrate to the Portico C and Rust namespaces. No forwarding
libraries are installed. The [verification guide](../dev/guides/testing.md)
covers independent package checks, headless tests, rendering and native
host integration. Device behavior needs separate runtime verification.
