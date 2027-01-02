//! Immediate-mode widgets with retained layout, interaction and semantic state.
//! Portico UI uses Optics for text layout and rendering, including embedded
//! [`optics_gfx::DisplayList`] viewports. It can run without a window.
//!
//! Choose how to host the toolkit.
//!
//! 1. **Headless** — use [`Ui::headless`] to test layout and interaction without a GPU.
//! 2. **Embedded** — use [`Ui::with_device`] and [`Snapshot::submit`] to draw
//!    immutable snapshots into an open Optics Canvas session.
//! 3. **Windowed** — use `portico-app` to connect the toolkit to the native
//!    event loop and Optics render adapter. Build widgets in each [`Frame`].
//!
//! Widget `.tooltip()` hints expose an accessible description immediately.
//! After 500 ms over the same widget, the hint opens by the pointer and
//! stays there until dismissal. [`PlaceOpts::tooltip`] places an explicit
//! overlay at a rectangle and leaves its lifetime to the caller.
//!
//! ```no_run
//! let mut ui = portico_ui::Ui::headless().unwrap();
//! let input = portico_ui::Input::default();
//! ui.frame(&input, |f| {
//!     f.column().show(|f| {
//!         f.label("Settings");
//!         let mut wrap = true;
//!         f.checkbox("Wrap", &mut wrap);
//!         if f.button("Save") { /* ... */ }
//!     });
//! });
//! ```

#![deny(rust_2018_idioms)]
#![cfg_attr(
    target_os = "android",
    expect(
        clippy::missing_const_for_thread_local,
        reason = "Clippy 1.100 flags Android's thread_local! expansion even for const initializers"
    )
)]

/// The 2D vector canvas and Vulkan rendering foundation (`CornerRadii`, etc.).
pub use optics_gfx as gfx;

/// Raw-bindings escape hatch (see the `gfx` crate's note). Kept `pub`
/// deliberately as the one documented unsafe escape hatch.
pub use portico_ui_sys as sys;

/// The caret blink period ui applies when a context does not override it
/// (Optics ADR-0151): one full on/off cycle, so a 530 ms half-cycle — the
/// cadence X11, Win32, AppKit and GTK converged on.
///
/// Mirrors `PORTICO_UI_CARET_BLINK_PERIOD_S` in ui's internal header. It is exposed
/// because "restore the default blink" has no entry point: [`Ui::set_caret_blink`]
/// spells "no blink" as `period <= 0`, so a host that disabled the blink for an
/// accessibility preference must name a period to bring it back. Without this
/// constant every such host would hardcode the number and silently drift from
/// the library.
pub const DEFAULT_CARET_BLINK_PERIOD_S: f32 = 1.06;

mod a11y;
pub mod builders;
mod context;
mod error;
mod feedback;
mod frame;
mod icon;
mod input;
mod layout;
pub mod motion;
pub mod patterns;
pub mod reactive;
mod skin;
mod snapshot;
mod strings;
#[cfg(test)]
mod tests;
mod theme;
mod types;
pub mod view;

pub use a11y::{A11yNode, A11yRole, AnnouncementPriority, a11y_flags};
pub use builders::{
    ButtonBuilder, ImageBuilder, ImageFit, LabelBuilder, ScrollAnchor, ScrollBuilder,
    ScrollbarPolicy, SelectableBuilder, SpanHit, TextEditBuilder, TextSpan, ViewportBuilder,
};
pub use context::{Ui, UiContext};
pub use error::{Error, GfxDiagnostic};
pub use feedback::{FeedbackEvent, FeedbackKind};
pub use frame::{FlexBuilder, Frame, GridBuilder, StackBuilder, TextBuf};
pub use icon::{IconId, IconPath, VectorIcon};
pub use input::{CanvasDrag, Input, KeyEvent, MouseButton, PointerKind, key, mods};
pub use layout::{
    Band, BorderEdges, Insets, LayoutOpts, PlaceMode, PlaceOpts, Shadow, TextOverflow,
};
pub use optics_gfx::CornerRadii;
pub use patterns::{SegmentedControl, SegmentedItem};
pub use skin::*;
pub use snapshot::Snapshot;
use strings::{CSTR_INLINE, NulTerminated, cstr};
pub use theme::{Style, Theme};
pub use types::{
    Align, ButtonVariant, CheckboxAppearance, Color, CursorHint, CursorPolicy, DndDropInfo,
    FontFaceDesc, FontFamily, Icon, KeyConvention, LabelOpts, NodeMotion, Overflow, PreeditMark,
    Rect, Response, SelectableOpts, SkinFn, SliderOpts, Stats, StyleResolved, TextEditOpts,
    TextLine, TextMetrics, WidgetContent, WidgetKind, WidgetRecord, WidgetState,
};

/// Version of the native headers used to generate these bindings.
pub const HEADER_VERSION: (u32, u32, u32) = (
    sys::PORTICO_UI_VERSION_MAJOR,
    sys::PORTICO_UI_VERSION_MINOR,
    sys::PORTICO_UI_VERSION_PATCH,
);

/// Check that the loaded `libportico_ui` matches the compiled headers exactly.
#[must_use]
pub fn version_matches_headers() -> bool {
    let (major, minor, patch) = HEADER_VERSION;
    version_check(major as i32, minor as i32, patch as i32)
}

/// The ui version string reported by the linked C library.
pub fn version() -> &'static str {
    // SAFETY: portico_ui_version_string returns a static NUL-terminated string.
    let p = unsafe { sys::portico_ui_version_string() };
    unsafe { std::ffi::CStr::from_ptr(p) }
        .to_str()
        .unwrap_or("<invalid>")
}

/// The linked library's packed version number — identical layout to
/// gfx's (`major << 16 | minor << 8 | patch`).
pub fn version_number() -> u32 {
    unsafe { sys::portico_ui_version_number() }
}

/// Return true only when the linked library matches all three version components.
pub fn version_check(major: i32, minor: i32, patch: i32) -> bool {
    unsafe { sys::portico_ui_version_check(major, minor, patch) }
}
