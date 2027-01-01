//! Safe Rust adapter for Portico's Optics presentation loop and headless driver.
//!
//! Connects [`portico_window`] to [`optics_gfx`] without requiring `portico-ui`,
//! enabling games and custom renderers to stay `#![forbid(unsafe_code)]` while
//! drawing directly into swapchain frames (`on_prepare`) or recording display
//! lists (`on_record`).

#![deny(rust_2018_idioms)]

pub mod headless;

pub use headless::{HeadlessBuilder, HeadlessConfig, HeadlessRender};
pub use optics_gfx as gfx;
pub use portico_render_sys as sys;
pub use portico_window as window;

use std::any::Any;
use std::cell::RefCell;
use std::ffi::{CString, c_void};
use std::marker::PhantomData;
use std::panic::{AssertUnwindSafe, catch_unwind, resume_unwind};
use window::sys as wsys;

/// Version of the native headers used to generate these bindings.
pub const HEADER_VERSION: (u32, u32, u32) = (
    sys::PORTICO_RENDER_VERSION_MAJOR,
    sys::PORTICO_RENDER_VERSION_MINOR,
    sys::PORTICO_RENDER_VERSION_PATCH,
);

/// Library version string returned by `libportico_render`.
#[must_use]
pub fn version() -> &'static str {
    // SAFETY: portico_render_version_string returns a static NUL-terminated string.
    unsafe {
        std::ffi::CStr::from_ptr(sys::portico_render_version_string())
            .to_str()
            .unwrap_or("?")
    }
}

/// Errors returned by [`RenderBuilder::run`].
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RunError {
    Platform(i32),
    BadTitle,
    BadAppId,
}

impl std::fmt::Display for RunError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Platform(rc) => write!(f, "portico_render_run exited with code {rc}"),
            Self::BadTitle => f.write_str("window title contains an interior NUL byte"),
            Self::BadAppId => f.write_str("application ID contains an interior NUL byte"),
        }
    }
}

impl std::error::Error for RunError {}

/// Window and presentation configuration for [`RenderBuilder`].
pub struct Config {
    pub(crate) title: CString,
    pub(crate) app_id: CString,
    pub(crate) width: i32,
    pub(crate) height: i32,
    pub(crate) dark: bool,
    pub(crate) log_raw: bool,
    pub(crate) no_clear: bool,
    pub(crate) client_side_decorations: bool,
}

impl Config {
    pub fn new(title: impl Into<String>) -> Result<Self, RunError> {
        let title = CString::new(title.into()).map_err(|_| RunError::BadTitle)?;
        Ok(Self {
            title,
            app_id: CString::new("org.portico.render").expect("static app ID is valid"),
            width: 960,
            height: 640,
            dark: false,
            log_raw: false,
            no_clear: false,
            client_side_decorations: false,
        })
    }

    pub fn app_id(mut self, app_id: impl Into<String>) -> Result<Self, RunError> {
        self.app_id = CString::new(app_id.into()).map_err(|_| RunError::BadAppId)?;
        Ok(self)
    }

    pub fn size(mut self, width: i32, height: i32) -> Self {
        self.width = width;
        self.height = height;
        self
    }

    pub fn force_dark(mut self) -> Self {
        self.dark = true;
        self
    }

    pub fn log_raw(mut self) -> Self {
        self.log_raw = true;
        self
    }

    pub fn no_clear(mut self) -> Self {
        self.no_clear = true;
        self
    }

    pub fn client_side_decorations(mut self) -> Self {
        self.client_side_decorations = true;
        self
    }
}

/// Callback-scoped borrowed graphics device passed to `on_start` / `on_stop`.
pub struct StartHost<'a> {
    device: Option<gfx::Device>,
    _scope: PhantomData<&'a ()>,
}

impl StartHost<'_> {
    pub(crate) unsafe fn from_raw(device: *mut sys::optics_gfx_device) -> Self {
        Self {
            device: if device.is_null() {
                None
            } else {
                // SAFETY: the render adapter guarantees the device is live for this callback.
                Some(unsafe { gfx::Device::borrow_raw(device) })
            },
            _scope: PhantomData,
        }
    }

    #[must_use]
    pub fn try_device(&self) -> Option<&gfx::Device> {
        self.device.as_ref()
    }

    pub fn device(&self) -> &gfx::Device {
        self.try_device()
            .expect("StartHost::device called without a GPU device (CPU headless session)")
    }
}

pub type StopHost<'a> = StartHost<'a>;

/// Callback-scoped GPU handles passed to `on_prepare` after frame acquisition
/// and before the primary Canvas replay pass.
pub struct PrepareHost<'a> {
    frame: gfx::Frame<'a>,
    canvas: gfx::Canvas,
    device: gfx::Device,
    scale: f32,
}

impl<'a> PrepareHost<'a> {
    pub(crate) unsafe fn from_raw(
        frame: *mut sys::optics_gfx_frame,
        canvas: *mut sys::optics_gfx_canvas,
        device: *mut sys::optics_gfx_device,
        scale: f32,
    ) -> Self {
        // SAFETY: portico_render guarantees all three handles are valid and exclusively
        // usable on this thread for the duration of prepare.
        Self {
            frame: unsafe { gfx::Frame::borrow_raw(frame) },
            canvas: unsafe { gfx::Canvas::borrow_raw(canvas) },
            device: unsafe { gfx::Device::borrow_raw(device) },
            scale,
        }
    }

    pub fn frame(&mut self) -> &mut gfx::Frame<'a> {
        &mut self.frame
    }

    pub fn canvas(&mut self) -> &mut gfx::Canvas {
        &mut self.canvas
    }

    pub fn device(&self) -> &gfx::Device {
        &self.device
    }

    pub fn scale(&self) -> f32 {
        self.scale
    }

    /// Borrow frame, canvas, device, and scale simultaneously so callers can
    /// run indexed passes and canvas overlays on the same swapchain frame.
    pub fn parts(&mut self) -> (&mut gfx::Frame<'a>, &mut gfx::Canvas, &gfx::Device, f32) {
        (&mut self.frame, &mut self.canvas, &self.device, self.scale)
    }
}

/// Callback-scoped display-list encoder passed to `on_record`.
pub struct RecordHost<'a> {
    encoder: gfx::Encoder,
    scale: f32,
    _scope: PhantomData<&'a mut gfx::Encoder>,
}

impl<'a> RecordHost<'a> {
    pub(crate) unsafe fn from_raw(encoder: *mut sys::optics_gfx_encoder, scale: f32) -> Self {
        Self {
            // SAFETY: portico_render lends this encoder exclusively for the callback.
            encoder: unsafe { gfx::Encoder::borrow_raw(encoder) },
            scale,
            _scope: PhantomData,
        }
    }

    pub fn encoder(&mut self) -> &mut gfx::Encoder {
        &mut self.encoder
    }

    pub fn scale(&self) -> f32 {
        self.scale
    }
}

pub(crate) type StartFn<'a> = Box<dyn FnMut(StartHost<'_>) -> bool + 'a>;
pub(crate) type StopFn<'a> = Box<dyn FnMut(StopHost<'_>) + 'a>;
pub(crate) type EventFn<'a> = Box<dyn FnMut(&window::Event) -> bool + 'a>;
pub(crate) type PrepareFn<'a> = Box<dyn FnMut(PrepareHost<'_>) + 'a>;
pub(crate) type RecordFn<'a> = Box<dyn FnMut(RecordHost<'_>) + 'a>;

pub(crate) struct Callbacks<'a> {
    pub start: Option<StartFn<'a>>,
    pub stop: Option<StopFn<'a>>,
    pub on_event: Option<EventFn<'a>>,
    pub prepare: Option<PrepareFn<'a>>,
    pub record: Option<RecordFn<'a>>,
}

pub(crate) struct CallbackState<'a> {
    callbacks: RefCell<Callbacks<'a>>,
    panics: RefCell<Vec<Box<dyn Any + Send>>>,
    quit: Option<fn()>,
}

impl<'a> CallbackState<'a> {
    pub(crate) fn new(callbacks: Callbacks<'a>, quit: Option<fn()>) -> Self {
        Self {
            callbacks: RefCell::new(callbacks),
            panics: RefCell::new(Vec::new()),
            quit,
        }
    }

    pub(crate) fn rethrow(&self) {
        if let Some(payload) = self.panics.take().into_iter().next() {
            resume_unwind(payload);
        }
    }

    unsafe fn call<T>(
        user: *mut c_void,
        fallback: T,
        f: impl FnOnce(&mut Callbacks<'a>) -> T,
    ) -> T {
        let state = unsafe { &*user.cast::<Self>() };
        if !state.panics.borrow().is_empty() {
            return fallback;
        }
        state.invoke(fallback, f)
    }

    fn invoke<T>(&self, fallback: T, f: impl FnOnce(&mut Callbacks<'a>) -> T) -> T {
        let Ok(mut callbacks) = self.callbacks.try_borrow_mut() else {
            return fallback;
        };
        match catch_unwind(AssertUnwindSafe(|| f(&mut callbacks))) {
            Ok(val) => val,
            Err(payload) => {
                self.panics.borrow_mut().push(payload);
                if let Some(quit) = self.quit {
                    quit();
                }
                fallback
            }
        }
    }
}

pub(crate) unsafe extern "C" fn cb_event(
    ev: *mut wsys::portico_window_event,
    user: *mut c_void,
) -> wsys::portico_window_event_disposition {
    use wsys::portico_window_event_disposition::*;
    if ev.is_null() || user.is_null() {
        return PORTICO_WINDOW_EVENT_PASS;
    }
    let pass = unsafe {
        CallbackState::call(user, true, |hooks| {
            hooks
                .on_event
                .as_mut()
                .is_none_or(|f| f(window::Event::from_raw(&*ev)))
        })
    };
    if pass {
        PORTICO_WINDOW_EVENT_PASS
    } else {
        PORTICO_WINDOW_EVENT_DROP
    }
}

pub(crate) unsafe extern "C" fn cb_start(
    device: *mut sys::optics_gfx_device,
    user: *mut c_void,
) -> bool {
    unsafe {
        CallbackState::call(user, false, |hooks| {
            hooks
                .start
                .as_mut()
                .is_none_or(|f| f(StartHost::from_raw(device)))
        })
    }
}

pub(crate) unsafe extern "C" fn cb_stop(device: *mut sys::optics_gfx_device, user: *mut c_void) {
    let state = unsafe { &*user.cast::<CallbackState<'_>>() };
    state.invoke((), |hooks| {
        if let Some(f) = &mut hooks.stop {
            f(unsafe { StopHost::from_raw(device) });
        }
    });
}

pub(crate) unsafe extern "C" fn cb_prepare(
    frame: *mut sys::optics_gfx_frame,
    canvas: *mut sys::optics_gfx_canvas,
    device: *mut sys::optics_gfx_device,
    scale: f32,
    user: *mut c_void,
) {
    unsafe {
        CallbackState::call(user, (), |hooks| {
            if let Some(f) = &mut hooks.prepare {
                f(PrepareHost::from_raw(frame, canvas, device, scale));
            }
        });
    }
}

pub(crate) unsafe extern "C" fn cb_record(
    enc: *mut sys::optics_gfx_encoder,
    scale: f32,
    user: *mut c_void,
) {
    unsafe {
        CallbackState::call(user, (), |hooks| {
            if let Some(f) = &mut hooks.record {
                f(RecordHost::from_raw(enc, scale));
            }
        });
    }
}

/// Fluent builder for running a native Optics-backed Portico window loop.
pub struct RenderBuilder<'a> {
    config: Config,
    start: Option<StartFn<'a>>,
    stop: Option<StopFn<'a>>,
    on_event: Option<EventFn<'a>>,
    prepare: Option<PrepareFn<'a>>,
    record: Option<RecordFn<'a>>,
}

impl<'a> RenderBuilder<'a> {
    pub fn new(config: Config) -> Self {
        Self {
            config,
            start: None,
            stop: None,
            on_event: None,
            prepare: None,
            record: None,
        }
    }

    pub fn on_start(mut self, f: impl FnMut(StartHost<'_>) -> bool + 'a) -> Self {
        self.start = Some(Box::new(f));
        self
    }

    pub fn on_stop(mut self, f: impl FnMut(StopHost<'_>) + 'a) -> Self {
        self.stop = Some(Box::new(f));
        self
    }

    pub fn on_event(mut self, f: impl FnMut(&window::Event) -> bool + 'a) -> Self {
        self.on_event = Some(Box::new(f));
        self
    }

    pub fn on_prepare(mut self, f: impl FnMut(PrepareHost<'_>) + 'a) -> Self {
        self.prepare = Some(Box::new(f));
        self
    }

    pub fn on_record(mut self, f: impl FnMut(RecordHost<'_>) + 'a) -> Self {
        self.record = Some(Box::new(f));
        self
    }

    /// Run the native window and presentation loop until closed or failed.
    pub fn run(self) -> Result<(), RunError> {
        let has_start = self.start.is_some();
        let has_stop = self.stop.is_some();
        let has_event = self.on_event.is_some();
        let has_prepare = self.prepare.is_some();
        let has_record = self.record.is_some();
        let state = CallbackState::new(
            Callbacks {
                start: self.start,
                stop: self.stop,
                on_event: self.on_event,
                prepare: self.prepare,
                record: self.record,
            },
            Some(window::window_close),
        );
        let opts = sys::portico_render_opts {
            title: self.config.title.as_ptr(),
            app_id: self.config.app_id.as_ptr(),
            width: self.config.width,
            height: self.config.height,
            dark: self.config.dark,
            ui: std::ptr::null(),
            log_raw: self.config.log_raw,
            no_clear: self.config.no_clear,
            client_side_decorations: self.config.client_side_decorations,
            on_event: has_event.then_some(cb_event),
            start: has_start.then_some(cb_start),
            stop: has_stop.then_some(cb_stop),
            record: has_record.then_some(cb_record),
            prepare: has_prepare.then_some(cb_prepare),
            user: std::ptr::from_ref(&state).cast_mut().cast(),
        };
        // SAFETY: `self.config` and `state` remain live and stationary until
        // `portico_render_run` returns.
        let rc = unsafe { sys::portico_render_run(&opts) };
        state.rethrow();
        if rc == 0 {
            Ok(())
        } else {
            Err(RunError::Platform(rc))
        }
    }
}
