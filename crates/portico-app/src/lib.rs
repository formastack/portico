//! Run Portico UI in a native window or a headless session using Optics.
//!
//! The shell connects the window loop, Optics render adapter and UI toolkit.
//! Your application owns navigation and durable state. Two callbacks
//! describe the interface and its optional canvas content.
//!
//! 1. **build** ([`Frame`] + [`Input`]) — inside an open `portico_ui_begin/end`
//!    pair. The host builds its chrome (immediate-mode ui widgets) and
//!    reads the per-frame [`Input`] snapshot to drive anything ui itself
//!    does not own.
//! 2. **record** ([`RecordHost`]) — on the UI thread, before the frame is
//!    submitted. The host records canvas content into an immutable display
//!    list; it is composited under the chrome. Use it for surfaces ui
//!    cannot describe (a document canvas, an image, a custom render path).
//!
//! ```no_run
//! use portico_app::{Application, Config};
//!
//! Application::builder(Config::new("Demo").unwrap())
//!     .on_record(|_host| { /* record document surface */ })
//!     .run(|_frame, _input| { /* build chrome */ })
//!     .unwrap();
//! ```
//!
//! Window control, cursors, dialogs and the colour-scheme query live in the
//! re-exported [`window`] crate; the UI toolkit lives in [`ui`] (with the
//! signature types [`Frame`], [`Input`], [`Ui`], and [`CursorHint`] also
//! re-exported at the crate root); and canvas recording types live in [`gfx`].

#![deny(rust_2018_idioms)]

use std::ffi::CString;

/// Raw-bindings escape hatch (see the `gfx` crate's note). Kept `pub`
/// deliberately as the one documented unsafe escape hatch.
pub use portico_app_sys as sys;

/// Optics graphics infrastructure for interactive software (`RecordHost::encoder`).
pub use optics_gfx as gfx;

/// The immediate-mode UI toolkit driven inside each frame.
pub use portico_ui as ui;

/// The platform shell this crate runs on: window, cursor, dialogs, pacing.
pub use portico_window as window;

/// UI types that appear directly in `portico-app` function signatures.
pub use portico_ui::{
    AnnouncementPriority, CursorHint, FeedbackEvent, FeedbackKind, Frame, Input, Ui, UiContext,
};

/// Version of the native headers used to generate these bindings.
/// Each native library must match its own headers, including the patch level.
pub const HEADER_VERSION: (u32, u32, u32) = (
    sys::PORTICO_APP_VERSION_MAJOR,
    sys::PORTICO_APP_VERSION_MINOR,
    sys::PORTICO_APP_VERSION_PATCH,
);

/// Check the loaded library before passing it any version-sensitive descriptors.
#[must_use]
pub fn version_matches_headers() -> bool {
    let (major, minor, patch) = HEADER_VERSION;
    version_check(major, minor, patch)
}

/// Library version string returned by `libportico_app`.
#[must_use]
pub fn version() -> &'static str {
    // SAFETY: portico_app_version_string returns a static NUL-terminated string.
    unsafe {
        std::ffi::CStr::from_ptr(sys::portico_app_version_string())
            .to_str()
            .unwrap_or("?")
    }
}

/// Packed `(major << 16) | (minor << 8) | patch` version integer.
#[must_use]
pub fn version_number() -> u32 {
    // SAFETY: pure query.
    unsafe { sys::portico_app_version_number() }
}

/// Return true only when the linked library matches all three version components.
#[must_use]
pub fn version_check(major: u32, minor: u32, patch: u32) -> bool {
    // SAFETY: pure query; the C signature takes int32s.
    unsafe { sys::portico_app_version_check(major as i32, minor as i32, patch as i32) }
}

/// Runtime ABI version mismatch detected by [`verify_abi`] (ADR-0008).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct AbiMismatch {
    pub library: &'static str,
    pub expected: (u32, u32, u32),
    pub found: &'static str,
}

impl std::fmt::Display for AbiMismatch {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        let (maj, min, pat) = self.expected;
        write!(
            f,
            "native library ABI mismatch for {}: headers expect {maj}.{min}.{pat}, loaded {}",
            self.library, self.found
        )
    }
}

impl std::error::Error for AbiMismatch {}

/// Verify that every linked native Portico and Optics library matches the exact
/// header version used to compile these Rust bindings (ADR-0008).
///
/// Called automatically at the start of [`Application::run`]; applications may
/// also invoke it during startup before constructing graphics resources.
pub fn verify_abi() -> Result<(), AbiMismatch> {
    if !version_matches_headers() {
        return Err(AbiMismatch {
            library: "libportico_app",
            expected: HEADER_VERSION,
            found: version(),
        });
    }
    if !window::version_matches_headers() {
        return Err(AbiMismatch {
            library: "libportico_window",
            expected: window::HEADER_VERSION,
            found: window::version(),
        });
    }
    if !ui::version_matches_headers() {
        return Err(AbiMismatch {
            library: "libportico_ui",
            expected: ui::HEADER_VERSION,
            found: ui::version(),
        });
    }
    let render_expected = (
        portico_render_sys::PORTICO_RENDER_VERSION_MAJOR,
        portico_render_sys::PORTICO_RENDER_VERSION_MINOR,
        portico_render_sys::PORTICO_RENDER_VERSION_PATCH,
    );
    // SAFETY: pure version query against the linked libportico_render.
    if !unsafe {
        portico_render_sys::portico_render_version_check(
            render_expected.0 as i32,
            render_expected.1 as i32,
            render_expected.2 as i32,
        )
    } {
        // SAFETY: portico_render_version_string returns a static NUL-terminated string.
        let found = unsafe {
            std::ffi::CStr::from_ptr(portico_render_sys::portico_render_version_string())
                .to_str()
                .unwrap_or("?")
        };
        return Err(AbiMismatch {
            library: "libportico_render",
            expected: render_expected,
            found,
        });
    }
    if !gfx::version_matches_headers() {
        return Err(AbiMismatch {
            library: "liboptics_gfx",
            expected: gfx::HEADER_VERSION,
            found: gfx::version(),
        });
    }
    Ok(())
}

mod callbacks;
pub mod headless;
pub use headless::{HeadlessApp, HeadlessAppBuilder, HeadlessConfig, HeadlessError};

mod recording;
pub use recording::{RecordCommands, RecordHost};

/// Scoped UI context and optional graphics device for application startup.
/// Create device-dependent resources such as text shapers and image uploads
/// before the first frame. Android device recovery can repeat this callback
/// after the previous device's stop hook. The lifetime `'a` keeps borrowed
/// handles within the callback.
pub struct StartHost<'a> {
    ui: ui::UiContext<'a>,
    device: Option<optics_gfx::Device>,
}

impl<'a> StartHost<'a> {
    pub(crate) unsafe fn from_raw(
        ui: *mut sys::portico_ui,
        device: *mut sys::optics_gfx_device,
    ) -> Self {
        // SAFETY: the application shell supplies live handles for this callback.
        Self {
            ui: unsafe { Ui::borrow_raw(ui) },
            device: if device.is_null() {
                None
            } else {
                Some(unsafe { optics_gfx::Device::borrow_raw(device) })
            },
        }
    }

    /// Borrow the live UI context during startup or shutdown.
    /// Helpers that also work with owned headless contexts should accept
    /// [`UiContext`] with the lifetime supplied by the caller.
    ///
    /// ```no_run
    /// use portico_app::{StartHost, Ui, UiContext, ui::{IconId, VectorIcon}};
    /// fn register(ui: &mut UiContext<'_>, icon: &VectorIcon) -> Option<IconId> {
    ///     ui.register_icon(icon)
    /// }
    /// fn start(mut host: StartHost<'_>, icon: &VectorIcon) {
    ///     let _ = register(host.ui(), icon);
    ///     let _ = register(&mut Ui::headless().unwrap(), icon);
    /// }
    /// ```
    ///
    /// An owned [`Ui`] cannot be swapped in to take the host's context.
    ///
    /// ```compile_fail
    /// use portico_app::{StartHost, Ui};
    /// fn take(mut host: StartHost<'_>) -> Ui {
    ///     std::mem::replace(host.ui(), Ui::headless().unwrap())
    /// }
    /// ```
    pub fn ui(&mut self) -> &mut UiContext<'a> {
        &mut self.ui
    }

    /// Borrow the renderer’s `optics_gfx::Device`, or `None` when running in
    /// CPU-only headless mode (`HeadlessConfig::cpu()`). Use
    /// [`gfx::Device::retain`] for a separately owned reference and release
    /// it along with its resources in the stop callback.
    #[must_use]
    pub fn try_optics_gfx_device(&self) -> Option<&optics_gfx::Device> {
        self.device.as_ref()
    }

    /// Borrow the renderer’s `optics_gfx::Device`. Avoid opening a second
    /// device in the same process.
    ///
    /// # Panics
    ///
    /// Panics if called in CPU-only headless mode (`HeadlessConfig::cpu()`),
    /// where no GPU device exists. Use [`Self::try_optics_gfx_device`] when a
    /// callback may run on CPU headless sessions.
    pub fn optics_gfx_device(&self) -> &optics_gfx::Device {
        self.try_optics_gfx_device().expect(
            "StartHost::optics_gfx_device called without a GPU device (CPU headless mode); use try_optics_gfx_device()",
        )
    }

    /// Borrowed native surface handles for the active native window, or `None`
    /// in headless sessions (ADR-0008).
    #[must_use]
    pub fn native_surface(&self) -> Option<window::NativeSurface> {
        window::native_surface()
    }
}

/// The stop callback borrows the same handles as [`StartHost`] after the
/// frame loop. Release resources created from [`StartHost::optics_gfx_device`]
/// before the renderer tears down UI and GPU resources.
pub type StopHost<'a> = StartHost<'a>;

/// Errors returned by [`Application::run`].
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RunError {
    /// A linked native Portico or Optics shared library did not match the
    /// compiled Rust binding headers.
    AbiMismatch(AbiMismatch),
    /// The platform returned a non-zero exit code.
    Platform(i32),
    /// The config contained a NULL byte in the title.
    BadTitle,
    /// The config contained a NULL byte in the desktop application ID.
    BadAppId,
}

impl std::fmt::Display for RunError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            RunError::AbiMismatch(err) => err.fmt(f),
            RunError::Platform(rc) => write!(f, "portico_app_run exited with code {rc}"),
            RunError::BadTitle => write!(f, "window title contains an interior NUL byte"),
            RunError::BadAppId => write!(f, "application ID contains an interior NUL byte"),
        }
    }
}

impl std::error::Error for RunError {}

/// Runtime DevTools activation policy (ADR-0195).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum DevtoolsMode {
    /// Disabled (default).
    #[default]
    Off,
    /// Enabled when `PORTICO_DEVTOOLS=1` or `PORTICO_DEVTOOLS=open`.
    Env,
    /// Toggle shortcut (`Ctrl+Shift+I` under the PC key convention, `Cmd+Option+I`
    /// under Mac, see [`Config::key_convention`]) active immediately.
    On,
}

/// Application configuration handed to [`Application::run`].
pub struct Config {
    title: CString,
    app_id: CString,
    width: i32,
    height: i32,
    dark: bool,
    log_raw: bool,
    no_clear: bool,
    client_side_decorations: bool,
    devtools: DevtoolsMode,
    key_convention: Option<ui::KeyConvention>,
}

impl Config {
    /// A default-sized window with the given title that follows the system
    /// colour scheme.
    pub fn new(title: impl Into<String>) -> Result<Config, RunError> {
        let title = CString::new(title.into()).map_err(|_| RunError::BadTitle)?;
        Ok(Config {
            title,
            app_id: CString::new("org.portico.app").expect("static app ID is valid"),
            width: 960,
            height: 640,
            dark: false,
            log_raw: false,
            no_clear: false,
            client_side_decorations: false,
            devtools: DevtoolsMode::Off,
            key_convention: None,
        })
    }

    /// Set the stable desktop application ID used by Wayland compositors
    /// for window grouping, launcher matching, and icon lookup.
    pub fn app_id(mut self, app_id: impl Into<String>) -> Result<Self, RunError> {
        self.app_id = CString::new(app_id.into()).map_err(|_| RunError::BadAppId)?;
        Ok(self)
    }

    /// Set the initial window size (logical pixels).
    pub fn size(mut self, width: i32, height: i32) -> Self {
        self.width = width;
        self.height = height;
        self
    }

    /// Keep window controls in the application's layout on Wayland and Win32.
    /// This opts out of server decoration negotiation for this window.
    /// Other platforms retain their native frames.
    pub fn client_side_decorations(mut self) -> Self {
        self.client_side_decorations = true;
        self
    }

    /// Force the dark theme instead of following the system preference.
    pub fn force_dark(mut self) -> Self {
        self.dark = true;
        self
    }

    /// Log raw platform input events to stderr (debugging).
    pub fn log_raw(mut self) -> Self {
        self.log_raw = true;
        self
    }

    /// Skip the per-frame background clear so content rendered in a pre-canvas
    /// `prepare` pass or full-bleed host canvas is preserved.
    pub fn no_clear(mut self) -> Self {
        self.no_clear = true;
        self
    }

    /// Configure runtime in-process DevTools (ADR-0195). Off by default;
    /// release builds compile DevTools out completely.
    pub fn devtools(mut self, mode: DevtoolsMode) -> Self {
        self.devtools = mode;
        self
    }

    /// Force a text-editing key convention (ADR-0202) instead of the
    /// platform's own. It also selects the DevTools toggle chord.
    pub fn key_convention(mut self, convention: ui::KeyConvention) -> Self {
        self.key_convention = Some(convention);
        self
    }
}

/// `None` is the platform's own convention (`PORTICO_UI_KEYS_NATIVE`).
fn key_convention_raw(convention: Option<ui::KeyConvention>) -> sys::portico_ui_key_convention {
    match convention {
        None => sys::portico_ui_key_convention::PORTICO_UI_KEYS_NATIVE,
        Some(ui::KeyConvention::Pc) => sys::portico_ui_key_convention::PORTICO_UI_KEYS_PC,
        Some(ui::KeyConvention::Mac) => sys::portico_ui_key_convention::PORTICO_UI_KEYS_MAC,
    }
}

/// The application entry point.
///
/// Wraps `portico_app_run`. `build` runs once per frame inside an open
/// `portico_ui_begin/end` pair, with `input` being the same [`Input`] snapshot
/// ui is consuming this frame. `record` (if `Some`) records host canvas
/// content into an immutable display list before the frame is submitted, so
/// it lands under the chrome. Blocks the calling thread until the window is
/// closed.
pub struct Application;

/// Fluent lifecycle builder for [`Application`], avoiding combinatorial
/// `run_with_*` methods and `None::<fn(RecordHost)>` turbofish noise.
///
/// The optional closures mirror the C `portico_app_opts` hooks in the
/// same order as the pre-fold event seam (`on_event`), resource setup
/// (`on_start`), per-frame build, host canvas recording (`on_record`), and
/// teardown (`on_stop`). Returning `false` from `on_event` drops
/// the event before ui folds it into the frame input (ADR-0107); this is the
/// only place a host can claim a global shortcut before a focused text field
/// sees it.
/// Pre-canvas GPU frame context passed to [`AppBuilder::on_prepare`].
///
/// Runs on the GPU presentation thread after frame acquisition and before canvas
/// replay, allowing applications to dispatch bindless Optics compute passes
/// directly into the recording frame with zero CPU readback.
pub struct PrepareHost<'a> {
    frame: gfx::Frame<'a>,
    device: gfx::Device,
    scale: f32,
}

impl<'a> PrepareHost<'a> {
    /// # Safety
    /// `frame` and `device` must be valid non-null Optics pointers alive for `'a`.
    pub(crate) unsafe fn from_raw(
        frame: *mut gfx::sys::optics_gfx_frame,
        device: *mut sys::optics_gfx_device,
        scale: f32,
    ) -> Self {
        Self {
            frame: unsafe { gfx::Frame::borrow_raw(frame.cast()) },
            device: unsafe { gfx::Device::borrow_raw(device.cast()) },
            scale,
        }
    }

    pub fn frame(&mut self) -> &mut gfx::Frame<'a> {
        &mut self.frame
    }

    #[must_use]
    pub fn device(&self) -> &gfx::Device {
        &self.device
    }

    #[must_use]
    pub const fn scale(&self) -> f32 {
        self.scale
    }
}

pub struct AppBuilder<
    S = fn(StartHost<'_>) -> bool,
    T = fn(StopHost<'_>),
    R = fn(RecordHost<'_>),
    P = fn(PrepareHost<'_>),
    E = fn(&window::Event) -> bool,
    F = fn(FeedbackEvent),
    A = fn(&str, AnnouncementPriority),
> {
    config: Config,
    start: Option<S>,
    stop: Option<T>,
    record: Option<R>,
    prepare: Option<P>,
    event: Option<E>,
    feedback: Option<F>,
    announce: Option<A>,
}

impl AppBuilder {
    pub fn new(config: Config) -> Self {
        Self {
            config,
            start: None,
            stop: None,
            record: None,
            prepare: None,
            event: None,
            feedback: None,
            announce: None,
        }
    }
}

impl<S, T, R, P, E, F, A> AppBuilder<S, T, R, P, E, F, A> {
    pub fn on_start<S2>(self, start: S2) -> AppBuilder<S2, T, R, P, E, F, A>
    where
        S2: FnMut(StartHost<'_>) -> bool,
    {
        AppBuilder {
            config: self.config,
            start: Some(start),
            stop: self.stop,
            record: self.record,
            prepare: self.prepare,
            event: self.event,
            feedback: self.feedback,
            announce: self.announce,
        }
    }

    pub fn on_stop<T2>(self, stop: T2) -> AppBuilder<S, T2, R, P, E, F, A>
    where
        T2: FnMut(StopHost<'_>),
    {
        AppBuilder {
            config: self.config,
            start: self.start,
            stop: Some(stop),
            record: self.record,
            prepare: self.prepare,
            event: self.event,
            feedback: self.feedback,
            announce: self.announce,
        }
    }

    pub fn on_record<R2>(self, record: R2) -> AppBuilder<S, T, R2, P, E, F, A>
    where
        R2: FnMut(RecordHost<'_>),
    {
        AppBuilder {
            config: self.config,
            start: self.start,
            stop: self.stop,
            record: Some(record),
            prepare: self.prepare,
            event: self.event,
            feedback: self.feedback,
            announce: self.announce,
        }
    }

    /// Install a pre-canvas GPU frame preparation callback (`portico_app_opts.prepare`).
    /// Runs inline on GPU sessions before UI canvas replay so compute passes can
    /// produce textures consumed directly by the UI in the same frame.
    pub fn on_prepare<P2>(self, prepare: P2) -> AppBuilder<S, T, R, P2, E, F, A>
    where
        P2: FnMut(PrepareHost<'_>),
    {
        AppBuilder {
            config: self.config,
            start: self.start,
            stop: self.stop,
            record: self.record,
            prepare: Some(prepare),
            event: self.event,
            feedback: self.feedback,
            announce: self.announce,
        }
    }

    /// Inspect a borrowed [`window::Event`] before input folding. A nested
    /// event from a synchronous window operation passes through without
    /// reentering the running callback. This hook is symmetric with
    /// [`crate::HeadlessAppBuilder::on_event`]. Return `true` to pass the
    /// event to the UI fold, or `false` to drop it. Undroppable events
    /// (`PORTICO_WINDOW_EVENT_F_UNDROPPABLE`) are still observed by the
    /// callback but window ignores a drop for them.
    pub fn on_event<E2>(self, event: E2) -> AppBuilder<S, T, R, P, E2, F, A>
    where
        E2: FnMut(&window::Event) -> bool,
    {
        AppBuilder {
            config: self.config,
            start: self.start,
            stop: self.stop,
            record: self.record,
            prepare: self.prepare,
            event: Some(event),
            feedback: self.feedback,
            announce: self.announce,
        }
    }

    /// Install a semantic interaction feedback sink (ADR-0213), called once per
    /// drained UI interaction cue after each frame build (click, toggle, hover
    /// enter, focus move, value change, submit, disabled rejection, or custom).
    pub fn on_feedback<F2>(self, feedback: F2) -> AppBuilder<S, T, R, P, E, F2, A>
    where
        F2: FnMut(FeedbackEvent),
    {
        AppBuilder {
            config: self.config,
            start: self.start,
            stop: self.stop,
            record: self.record,
            prepare: self.prepare,
            event: self.event,
            feedback: Some(feedback),
            announce: self.announce,
        }
    }

    /// Install a live-region announcement sink (ADR-0191), called once per
    /// drained UI announcement after each frame build.
    pub fn on_announce<A2>(self, announce: A2) -> AppBuilder<S, T, R, P, E, F, A2>
    where
        A2: FnMut(&str, AnnouncementPriority),
    {
        AppBuilder {
            config: self.config,
            start: self.start,
            stop: self.stop,
            record: self.record,
            prepare: self.prepare,
            event: self.event,
            feedback: self.feedback,
            announce: Some(announce),
        }
    }

    pub fn run<B>(self, build: B) -> Result<(), RunError>
    where
        B: FnMut(&mut Frame<'_>, &Input),
        S: FnMut(StartHost<'_>) -> bool,
        T: FnMut(StopHost<'_>),
        R: FnMut(RecordHost<'_>),
        P: FnMut(PrepareHost<'_>),
        E: FnMut(&window::Event) -> bool,
        F: FnMut(FeedbackEvent),
        A: FnMut(&str, AnnouncementPriority),
    {
        Application::run_impl(
            self.config,
            self.start,
            self.stop,
            build,
            self.record,
            self.prepare,
            self.event,
            self.feedback,
            self.announce,
        )
    }
}

impl Application {
    /// Start a fluent [`AppBuilder`] for lifecycle hooks (`on_start`, `on_stop`,
    /// optional `on_record`).
    pub fn builder(config: Config) -> AppBuilder {
        AppBuilder::new(config)
    }
    /// Run the application until the user closes the window. Blocks the
    /// calling thread; callbacks run on it. See [`Config`] for the setup
    /// surface and the crate docs for the callback model.
    pub fn run<B>(config: Config, build: B) -> Result<(), RunError>
    where
        B: FnMut(&mut Frame<'_>, &Input),
    {
        Self::run_impl(
            config,
            None::<fn(StartHost<'_>) -> bool>,
            None::<fn(StopHost<'_>)>,
            build,
            None::<fn(RecordHost<'_>)>,
            None::<fn(PrepareHost<'_>)>,
            None::<fn(&window::Event) -> bool>,
            None::<fn(FeedbackEvent)>,
            None::<fn(&str, AnnouncementPriority)>,
        )
    }

    /// Like [`Application::run`] with a startup callback invoked after
    /// renderer and UI setup, before the first frame (see [`StartHost`]).
    /// Returning `false` aborts the run.
    pub fn run_with_start<B, S>(config: Config, start: S, build: B) -> Result<(), RunError>
    where
        B: FnMut(&mut Frame<'_>, &Input),
        S: FnMut(StartHost<'_>) -> bool,
    {
        Self::run_impl(
            config,
            Some(start),
            None::<fn(StopHost<'_>)>,
            build,
            None::<fn(RecordHost<'_>)>,
            None::<fn(PrepareHost<'_>)>,
            None::<fn(&window::Event) -> bool>,
            None::<fn(FeedbackEvent)>,
            None::<fn(&str, AnnouncementPriority)>,
        )
    }

    /// `start` runs after renderer and UI setup and before the first frame.
    /// Returning `false` aborts the run. Release device-backed resources in
    /// `stop` after the frame loop and before renderer teardown. The optional
    /// `record` callback records host canvas commands.
    pub fn run_with_lifecycle<B, S, T, R>(
        config: Config,
        start: Option<S>,
        stop: Option<T>,
        build: B,
        record: Option<R>,
    ) -> Result<(), RunError>
    where
        B: FnMut(&mut Frame<'_>, &Input),
        S: FnMut(StartHost<'_>) -> bool,
        T: FnMut(StopHost<'_>),
        R: FnMut(RecordHost<'_>),
    {
        Self::run_impl(
            config,
            start,
            stop,
            build,
            record,
            None::<fn(PrepareHost<'_>)>,
            None::<fn(&window::Event) -> bool>,
            None::<fn(FeedbackEvent)>,
            None::<fn(&str, AnnouncementPriority)>,
        )
    }

    /// Run an application with a host canvas recorder (ADR-0127).
    ///
    /// The `record` closure records vector drawing into the borrowed
    /// [`RecordCommands`]. The resulting immutable display list is submitted
    /// by the same presentation pipeline as ui chrome, on every backend.
    pub fn run_with_record<B, R>(
        config: Config,
        build: B,
        record: Option<R>,
    ) -> Result<(), RunError>
    where
        B: FnMut(&mut Frame<'_>, &Input),
        R: FnMut(RecordHost<'_>),
    {
        Self::run_impl(
            config,
            None::<fn(StartHost<'_>) -> bool>,
            None::<fn(StopHost<'_>)>,
            build,
            record,
            None::<fn(PrepareHost<'_>)>,
            None::<fn(&window::Event) -> bool>,
            None::<fn(FeedbackEvent)>,
            None::<fn(&str, AnnouncementPriority)>,
        )
    }

    #[allow(clippy::too_many_arguments)]
    fn run_impl<B, S, T, R, P, E, F, A>(
        config: Config,
        start: Option<S>,
        stop: Option<T>,
        build: B,
        record: Option<R>,
        prepare: Option<P>,
        event: Option<E>,
        feedback: Option<F>,
        announce: Option<A>,
    ) -> Result<(), RunError>
    where
        B: FnMut(&mut Frame<'_>, &Input),
        S: FnMut(StartHost<'_>) -> bool,
        T: FnMut(StopHost<'_>),
        R: FnMut(RecordHost<'_>),
        P: FnMut(PrepareHost<'_>),
        E: FnMut(&window::Event) -> bool,
        F: FnMut(FeedbackEvent),
        A: FnMut(&str, AnnouncementPriority),
    {
        verify_abi().map_err(RunError::AbiMismatch)?;
        let state = callbacks::State::new(
            config,
            callbacks::Callbacks {
                build: Box::new(build),
                start: start.map(|f| Box::new(f) as callbacks::StartFn<'_>),
                stop: stop.map(|f| Box::new(f) as callbacks::StopFn<'_>),
                record: record.map(|f| Box::new(f) as callbacks::RecordFn<'_>),
                prepare: prepare.map(|f| Box::new(f) as callbacks::PrepareFn<'_>),
                on_event: event.map(|f| Box::new(f) as callbacks::EventFn<'_>),
                on_feedback: feedback.map(|f| Box::new(f) as callbacks::FeedbackFn<'_>),
                on_announce: announce.map(|f| Box::new(f) as callbacks::AnnounceFn<'_>),
            },
            Some(Self::quit),
        );
        // SAFETY: this synchronous call keeps state and its configuration
        // alive until all callbacks, including teardown, have returned.
        let rc = unsafe { sys::portico_app_run(&state.opts()) };
        state.rethrow();
        if rc != 0 {
            return Err(RunError::Platform(rc));
        }
        Ok(())
    }

    /// Request the active application window to close cleanly.
    pub fn quit() {
        unsafe { sys::portico_app_quit() };
    }

    /// Request one more frame at the display's active animation cadence.
    ///
    /// Thread-affine to the thread running [`Application::run`] (no-op outside
    /// an active app). From any foreign thread (worker or OS callback), wake
    /// the loop via `Application::post(Application::request_frame)`.
    pub fn request_frame() {
        unsafe { sys::portico_app_request_frame() };
    }

    /// Post a closure to the main thread. Accepted work runs exactly once,
    /// including during shutdown. See [`window::post_to_main_thread`].
    pub fn post<F: FnOnce() + Send + 'static>(f: F) -> bool {
        window::post_to_main_thread(f)
    }

    /// Query the active application window's logical size (`(width, height)`).
    /// Returns `None` outside an active run.
    #[must_use]
    pub fn geometry() -> Option<(i32, i32)> {
        let mut w: i32 = 0;
        let mut h: i32 = 0;
        if unsafe { sys::portico_app_get_geometry(&mut w, &mut h) } {
            Some((w, h))
        } else {
            None
        }
    }

    /// Toggle runtime DevTools on the active application (ADR-0195).
    /// No-op when DevTools are compiled out or disabled for the run.
    pub fn toggle_devtools() {
        unsafe { sys::portico_app_toggle_devtools() };
    }

    /// Whether the running application resolves to the dark scheme: forced
    /// dark, or the live desktop preference. A field read, safe to poll per
    /// frame from a host that paints its own palette.
    #[must_use]
    pub fn prefers_dark() -> bool {
        unsafe { sys::portico_app_prefers_dark() }
    }
}

/// The semantic cursor ui reports for the hovered widget, as the platform
/// cursor window shows for it. The application shell translates hints every
/// frame. Hosts that draw their own cursor can use the same mapping.
pub fn cursor_for_hint(hint: CursorHint) -> window::Cursor {
    match hint {
        CursorHint::Default => window::Cursor::Default,
        CursorHint::Pointer => window::Cursor::Pointer,
        CursorHint::Text => window::Cursor::Text,
        CursorHint::ResizeEw => window::Cursor::ResizeEw,
        CursorHint::ResizeNs => window::Cursor::ResizeNs,
        CursorHint::Grab => window::Cursor::Grab,
        CursorHint::Grabbing => window::Cursor::Grabbing,
        CursorHint::Busy => window::Cursor::Busy,
        CursorHint::Crosshair => window::Cursor::Crosshair,
        CursorHint::NotAllowed => window::Cursor::NotAllowed,
        CursorHint::ResizeNwse => window::Cursor::ResizeNwse,
        CursorHint::ResizeNesw => window::Cursor::ResizeNesw,
        CursorHint::Move => window::Cursor::Move,
        CursorHint::Copy => window::Cursor::Copy,
        CursorHint::ZoomIn => window::Cursor::ZoomIn,
        CursorHint::ZoomOut => window::Cursor::ZoomOut,
        CursorHint::Hidden => window::Cursor::Hidden,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn portico_ui_cursor_hints_map_to_platform_cursor_shapes() {
        assert_eq!(
            cursor_for_hint(CursorHint::Default),
            window::Cursor::Default
        );
        assert_eq!(
            cursor_for_hint(CursorHint::Pointer),
            window::Cursor::Pointer
        );
        assert_eq!(cursor_for_hint(CursorHint::Text), window::Cursor::Text);
        assert_eq!(
            cursor_for_hint(CursorHint::ResizeEw),
            window::Cursor::ResizeEw
        );
        assert_eq!(
            cursor_for_hint(CursorHint::ResizeNs),
            window::Cursor::ResizeNs
        );
        assert_eq!(cursor_for_hint(CursorHint::Grab), window::Cursor::Grab);
        assert_eq!(
            cursor_for_hint(CursorHint::Grabbing),
            window::Cursor::Grabbing
        );
    }

    #[test]
    fn config_new_rejects_interior_nul() {
        assert!(matches!(Config::new("a\0b"), Err(RunError::BadTitle)));
        assert!(matches!(Config::new("\0"), Err(RunError::BadTitle)));
    }

    #[test]
    fn config_new_defaults() {
        let cfg = Config::new("Demo").unwrap();
        assert_eq!(cfg.title.to_str().unwrap(), "Demo");
        assert_eq!(cfg.app_id.to_str().unwrap(), "org.portico.app");
        assert_eq!((cfg.width, cfg.height), (960, 640));
        assert!(!cfg.dark);
        assert!(!cfg.log_raw);
        assert!(!cfg.no_clear);
        assert!(!cfg.client_side_decorations);
        assert_eq!(cfg.devtools, DevtoolsMode::Off);
    }

    #[test]
    fn config_builders_set_fields() {
        let cfg = Config::new("x")
            .unwrap()
            .app_id("io.example.Demo")
            .unwrap()
            .size(720, 480)
            .client_side_decorations()
            .force_dark()
            .log_raw()
            .no_clear()
            .devtools(DevtoolsMode::Env);
        assert_eq!((cfg.width, cfg.height), (720, 480));
        assert_eq!(cfg.app_id.to_str().unwrap(), "io.example.Demo");
        assert!(cfg.dark);
        assert!(cfg.log_raw);
        assert!(cfg.no_clear);
        assert!(cfg.client_side_decorations);
        assert_eq!(cfg.devtools, DevtoolsMode::Env);
    }

    #[test]
    fn version_matches_cargo_package_and_window() {
        assert_eq!(version(), env!("CARGO_PKG_VERSION"));
        assert_eq!(version_number(), window::version_number());
        let mut parts = version().split('.');
        let major: u32 = parts.next().unwrap().parse().unwrap();
        let minor: u32 = parts.next().unwrap().parse().unwrap();
        let patch: u32 = parts.next().unwrap().parse().unwrap();
        assert_eq!(HEADER_VERSION, (major, minor, patch));
        assert!(version_matches_headers());
        assert!(version_check(major, minor, patch));
        assert!(!version_check(major + 1, 0, 0));
        assert_eq!(verify_abi(), Ok(()));
    }

    #[test]
    fn abi_mismatch_display_and_headless_surface_is_none() {
        let err = AbiMismatch {
            library: "libportico_ui",
            expected: (0, 0, 8),
            found: "0.0.7",
        };
        assert!(err.to_string().contains("libportico_ui"));
        assert!(err.to_string().contains("0.0.8"));
        assert!(RunError::AbiMismatch(err).to_string().contains("0.0.7"));

        let mut saw_surface = true;
        let app = HeadlessApp::builder(Config::new("Surface").unwrap(), HeadlessConfig::cpu())
            .on_start(|host| {
                saw_surface = host.native_surface().is_some();
                true
            })
            .start(|_, _| {})
            .unwrap();
        drop(app);
        assert!(!saw_surface);
    }

    #[test]
    fn run_error_display() {
        assert_eq!(
            RunError::Platform(7).to_string(),
            "portico_app_run exited with code 7"
        );
        assert_eq!(
            RunError::BadTitle.to_string(),
            "window title contains an interior NUL byte"
        );
        assert_eq!(
            RunError::BadAppId.to_string(),
            "application ID contains an interior NUL byte"
        );
    }

    #[test]
    fn config_rejects_interior_nul_in_app_id() {
        assert!(matches!(
            Config::new("Demo").unwrap().app_id("io.example\0Demo"),
            Err(RunError::BadAppId)
        ));
    }

    #[test]
    fn reexported_motion_module_is_reachable() {
        let mut s = crate::ui::motion::Spring::new(0.0);
        let v = s.advance(
            1.0,
            crate::ui::motion::SpringParams::snappy(),
            1.0 / 60.0,
            true,
        );
        assert_eq!(v, 1.0);
    }

    /// Compile-only check that the full-lifecycle entry point keeps its
    /// signature (start/stop trampolines wired, ADR-0045). Never called:
    /// it would open a window.
    #[allow(dead_code)]
    fn run_with_lifecycle_signature() {
        let cfg = Config::new("sig").unwrap();
        let _ = Application::run_with_lifecycle(
            cfg,
            None::<fn(StartHost<'_>) -> bool>,
            None::<fn(StopHost<'_>)>,
            |_f: &mut Frame<'_>, _i: &Input| {},
            None::<fn(RecordHost<'_>)>,
        );
    }
}

#[cfg(test)]
mod key_convention_tests {
    use super::*;

    #[test]
    fn maps_every_convention_to_its_c_value() {
        use sys::portico_ui_key_convention as K;
        assert_eq!(key_convention_raw(None), K::PORTICO_UI_KEYS_NATIVE);
        assert_eq!(
            key_convention_raw(Some(ui::KeyConvention::Pc)),
            K::PORTICO_UI_KEYS_PC
        );
        assert_eq!(
            key_convention_raw(Some(ui::KeyConvention::Mac)),
            K::PORTICO_UI_KEYS_MAC
        );
    }
}
