---
id: ADR-0003
title: "Pair graphics bindings and native SDK at one Optics revision"
status: draft
date: 2026-12-30
scope: [build-system, rust, render, ui, app, distribution]
amends: [ADR-0002]
superseded_by: null
negative_knowledge: true
---

# 0003. Pair graphics bindings and native SDK at one Optics revision

- Status: Draft
- Date: 2026-12-30
- Decider: Pending
- Decision record: Pending

## Context and problem statement

The [platform split](0002-renderer-independent-platform.md) lets a native
application build without Optics. For graphics, the original dependency
version 0.0.137 also identified the earlier combined SDK. Cargo selected
one Git revision while the native CI checkout could advance independently.
A successful build of the two repositories in isolation could miss an
incompatible combination in a downstream application.

## Decision

Replace the fixed 0.0.137 constraint in the consequences of ADR-0002
with an independently updated, exact SDK requirement. The 0.0.138
Portico number in that record was a development target inherited from
the combined distribution. Start the independent Portico release series
at 0.0.1 with Optics 0.0.138. Preserve the root platform workspace and
its isolated lockfile. The following boundaries apply to graphics consumers.

- Optics owns the SDK version, its libraries, headers, shaders and Rust
  bindings. Portico owns the set of Optics packages used by render, UI
  and app. A Portico release need not share the Optics version number.
- [Meson](../../meson.build) records the native version required for the
  optional stack. A C build needs only pkg-config and the SDK for this
  dependency. The [graphics manifest](../../crates/Cargo.toml) supplies
  the canonical Git revision and repeats the exact native version for
  Cargo. Each member inherits those dependencies.
- [CI](../../.github/actions/checkout-optics/action.yml) resolves the
  checkout from the manifest. The [revision check](../../tools/optics_revision.py)
  rejects drift between that manifest, Meson and the unpatched graphics
  lockfile before building. A linked worktree can patch all three Rust
  dependencies to the same local source during development.
- Runtime version predicates compare the entire Portico version, just
  as the installed component requirements do. Check Optics separately
  when calling it directly. Keep the version number for ordering.

## Alternatives and evidence

A release tag and a Git revision can give Cargo two source identities for
one native library. A separate CI override introduces a third choice of
revision. A shared workspace would make Cargo resolve graphics packages
for native-only applications. Generating Meson configuration from Cargo
would add a manifest parser to the native build. The two native package
managers can express their constraints directly and a small check can
compare them.

The [selection tests](../../tests/project/test_optics_revision.py) cover
stale locks, path patches and mixed sources. The [external client](../../tools/ci/check-rust-consumer.py)
loads both installed SDKs, links statically and dynamically, then exercises
a headless frame using the public API. The [platform build](../dev/guides/testing.md)
still runs independently.

## Consequences

Land the exact Optics commit before distributing the Portico revision
that depends on it. Update the dependency declarations and graphics
lockfile together. The default Git workflow requires access to that
commit. Applications using installed libraries still need a
controlled package source because a version cannot identify local edits.

## References

- [Release procedure](../dev/guides/release.md)
- [Rust integration](../how-to/use-portico-from-rust.md)
