//! Raw FFI bindings to `libportico_ui`.
//!
//! Generated at build time by bindgen from `<portico/ui.h>`, so the bindings
//! always match the C header pkg-config resolves. Set `PORTICO_UI_SOURCE_DIR` to
//! pin a specific checkout. The gfx types ui's API speaks (`optics_gfx_canvas`,
//! `optics_gfx_color`, `optics_gfx_rect`, ...) are NOT duplicated here: they are
//! re-exported from `optics_gfx_sys` (via a build-time `raw_line`), so there is
//! one definition of each across the stack. This crate is `unsafe` by
//! nature; prefer the safe `portico-ui` wrapper crate for application code.
#![allow(non_upper_case_globals)]
#![allow(non_camel_case_types)]
#![allow(non_snake_case)]
#![allow(dead_code)]
#![allow(clippy::all)]

include!(concat!(env!("OUT_DIR"), "/bindings.rs"));
