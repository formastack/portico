//! Android entry point for a Portico application built as a Rust cdylib.
//!
//! Call `portico_android::main!` once at module scope. The entry function receives owned
//! private directories on the NDK glue thread and starts the application loop.
//! Keep startup brief so the looper can process the first Activity commands.

#![deny(unsafe_op_in_unsafe_fn)]

#[cfg(any(target_os = "android", test))]
mod activity;
#[cfg(target_os = "android")]
mod entry;

#[cfg(target_os = "android")]
pub use activity::Activity;
#[cfg(target_os = "android")]
pub use entry::*;
