//! Native windows, input events, application lifecycle and frame pacing.
//!
//! Use [`Window::run`] and [`Handler`] to present with your own renderer.
//! Portico owns the native handles and event loop. The handler borrows
//! handles for drawing and receives pause and resume notifications
//! independently of surface attachment. This crate also provides
//!
//! - window control ([`window_close`], [`window_maximize`], ...) and
//!   [`set_cursor`] and [`set_cursor_image`];
//! - frame pacing requests ([`request_animation_frame`], ...);
//! - [`system_prefers_dark`] / [`ColorScheme`] and the scheme watcher;
//! - [`query_a11y_prefs`] / [`A11yPrefs`] and the accessibility preference watcher;
//! - native file dialogs ([`pick_file`], [`FileDialog`]), capability queries
//!   and drag-and-drop.
//!
//! For Portico widgets rendered with Optics, use `portico_app::Application`.
//! Other UI integrations can use the host interface in [`sys`].

#![deny(rust_2018_idioms)]

/// Native C interface for integrations using the low-level ABI.
pub use portico_window_sys as sys;

mod a11y_prefs;
#[cfg(target_os = "android")]
pub mod android;
mod capability;
mod control;
mod cursor;
mod dialog;
pub mod dnd;
/// Safe, platform-neutral read accessors for a raw intercepted
/// `portico_window_event`. Hosts that only inspect events (global shortcuts,
/// close interception) do not need to touch the tagged union directly.
pub mod event;
pub use event::Event;
mod pacing;
mod runner;
#[cfg(test)]
mod tests;
mod theme;

pub use a11y_prefs::*;
pub use capability::*;
pub use control::*;
pub use cursor::*;
pub use dialog::*;
pub use pacing::*;
pub use runner::*;
pub use theme::*;

/// Version of the native headers used to generate these bindings.
pub const HEADER_VERSION: (u32, u32, u32) = (
    sys::PORTICO_WINDOW_VERSION_MAJOR,
    sys::PORTICO_WINDOW_VERSION_MINOR,
    sys::PORTICO_WINDOW_VERSION_PATCH,
);

/// Check that the loaded `libportico_window` matches the compiled headers exactly.
#[must_use]
pub fn version_matches_headers() -> bool {
    let (major, minor, patch) = HEADER_VERSION;
    version_check(major, minor, patch)
}

/// Library version string returned by `libportico_window`.
pub fn version() -> &'static str {
    unsafe {
        std::ffi::CStr::from_ptr(sys::portico_window_version_string())
            .to_str()
            .unwrap_or("?")
    }
}

/// Packed `(major << 16) | (minor << 8) | patch` version integer.
pub fn version_number() -> u32 {
    // SAFETY: pure query.
    unsafe { sys::portico_window_version_number() }
}

/// Return true only when the linked library matches all three version components.
pub fn version_check(major: u32, minor: u32, patch: u32) -> bool {
    // SAFETY: pure query; the C signature takes int32s.
    unsafe { sys::portico_window_version_check(major as i32, minor as i32, patch as i32) }
}
