# Portico changelog

## Unreleased

- Extract the native window hosts, UI toolkit and application shell from
  Optics. Install Portico headers, libraries and pkg-config files separately.
  The [migration guide](README.md#migrate-an-existing-client) covers C,
  Rust and Android entry points.
- Provide safe and raw Rust bindings, application directory resolution and
  reusable Android NativeActivity startup.
