//! Raw C bindings to Portico's optional Optics render adapter.
//!
//! The adapter manages Optics device and surface references, frame submission
//! and offscreen readback. The native window and event loop belong to
//! `portico-window`, which also works with an application's own renderer.
#![allow(non_upper_case_globals)]
#![allow(non_camel_case_types)]
#![allow(non_snake_case)]
#![allow(dead_code)]
#![allow(clippy::all)]

include!(concat!(env!("OUT_DIR"), "/bindings.rs"));
