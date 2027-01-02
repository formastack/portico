# Portico decisions

Portico begins with the application framework extracted from
[Optics](https://github.com/formastack/optics/tree/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr).
Identifiers in inherited source comments refer to that historical register.
New Portico decisions are recorded here. Follow the
[decision process](../governance.md#decisions) and [record format](template.md).

## Records

| # | Decision | Status | Amended by |
|---|---|---|---|
| 0001 | [Portico as a sibling native application framework](0001-native-application-framework.md) | Accepted | [0002](0002-renderer-independent-platform.md) |
| 0002 | [Renderer-independent native services and presentation](0002-renderer-independent-platform.md) | Accepted | [0005](0005-physical-scancodes-extended-buttons-and-pointer-lock.md), [0006](0006-audio-pause-gamepad-haptics-and-rust-render-crate.md), [0007](0007-client-caption-regions.md), [0008](0008-framework-application-boundary-and-primitives.md) |
| 0003 | [Pair graphics bindings and native SDK at one Optics revision](0003-graphics-sdk-pairing.md) | Draft |  |
| 0004 | [Keep drag negotiation in window and drop targeting in UI](0004-native-drag-negotiation.md) | Draft |  |
| 0005 | [Physical scancodes, extended mouse buttons, and relative pointer lock](0005-physical-scancodes-extended-buttons-and-pointer-lock.md) | Accepted |  |
| 0006 | [Audio pause control, gamepad haptics/metadata, and safe portico-render Rust crate](0006-audio-pause-gamepad-haptics-and-rust-render-crate.md) | Accepted |  |
| 0007 | [Unified client caption regions and cross-platform window frame interaction](0007-client-caption-regions.md) | Accepted |  |
| 0008 | [Framework-application boundary: mechanism primitives, native host contracts, and renderer-independent frame policy](0008-framework-application-boundary-and-primitives.md) | Accepted |  |
