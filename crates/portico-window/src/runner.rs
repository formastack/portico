//! Synchronous window loop for applications that own their renderer.
use std::any::Any;
use std::cell::RefCell;
use std::ffi::{CString, c_void};
use std::panic::{AssertUnwindSafe, catch_unwind, resume_unwind};

use crate::sys::{self, portico_window_event_disposition as Disposition};

/// Initial window preferences. Zero extents select platform defaults.
#[derive(Debug, Clone, Copy, Default)]
pub struct Config<'a> {
    pub title: &'a str,
    pub app_id: Option<&'a str>,
    pub width: i32,
    pub height: i32,
    pub dark: bool,
    pub log_raw: bool,
    pub client_side_decorations: bool,
}

impl<'a> Config<'a> {
    pub fn new(title: &'a str) -> Self {
        Self {
            title,
            ..Self::default()
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RunError {
    InteriorNul,
    Native(i32),
}

impl std::fmt::Display for RunError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::InteriorNul => f.write_str("window title or app id contains an embedded NUL"),
            Self::Native(code) => write!(f, "window loop failed with status {code}"),
        }
    }
}

impl std::error::Error for RunError {}

/// Application activity, independent of window focus and surface attachment.
/// Desktop loops resume once and pause at shutdown. Android can repeat both
/// transitions while the same application and renderer remain alive.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Lifecycle {
    Resumed,
    Paused,
}

/// Native handles borrowed from the platform. The application may create
/// resources for these handles on attach and must release them on detach.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Handles {
    Wayland {
        display: *mut c_void,
        surface: *mut c_void,
    },
    Win32 {
        instance: *mut c_void,
        hwnd: *mut c_void,
    },
    Android {
        window: *mut c_void,
    },
    Cocoa {
        metal_layer: *mut c_void,
    },
}

/// A callback-scoped view of the current native surface.
#[derive(Debug, Clone, Copy)]
pub struct Surface<'a>(&'a sys::portico_window_surface);

impl<'a> Surface<'a> {
    pub(crate) fn from_raw(raw: &'a sys::portico_window_surface) -> Self {
        Self(raw)
    }

    /// The platform continues to own these handles. Never destroy them or
    /// dereference a saved pointer after the corresponding detach.
    pub fn handles(self) -> Handles {
        use sys::portico_window_surface_kind::*;
        let display = self.0.display;
        let window = self.0.window;
        match self.0.kind {
            PORTICO_WINDOW_SURFACE_WAYLAND => Handles::Wayland {
                display,
                surface: window,
            },
            PORTICO_WINDOW_SURFACE_WIN32 => Handles::Win32 {
                instance: display,
                hwnd: window,
            },
            PORTICO_WINDOW_SURFACE_ANDROID => Handles::Android { window },
            PORTICO_WINDOW_SURFACE_COCOA => Handles::Cocoa {
                metal_layer: window,
            },
        }
    }

    /// Current drawable extent in physical pixels.
    pub fn pixel_size(self) -> (u32, u32) {
        (self.0.width, self.0.height)
    }

    pub fn scale(self) -> f32 {
        self.0.scale
    }
}

/// Folded input for one frame. Pointer coordinates are in logical pixels.
#[derive(Clone, Copy)]
pub struct Input<'a>(pub &'a sys::portico_window_input);

impl<'a> Input<'a> {
    /// Current level, even when the bounded edge history has overflowed.
    pub fn key_down(self, key: i32) -> bool {
        key > 0
            && key <= sys::PORTICO_WINDOW_KEY_F12 as i32
            && self.0.key_state.down[key as usize / 32] & (1 << (key % 32)) != 0
    }

    pub fn keys(self) -> &'a [sys::portico_window_key_event] {
        &self.0.keys[..(self.0.key_count as usize).min(self.0.keys.len())]
    }

    /// UTF-8 committed this frame. For IME composition see `input.0.preedit_utf8`.
    pub fn text(self) -> &'a str {
        let bytes = &self.0.text_utf8;
        // SAFETY: C char is an 8-bit integer. Keep the scan within this array,
        // even if the input came from user code and lacks a trailing NUL.
        let bytes = unsafe { std::slice::from_raw_parts(bytes.as_ptr().cast(), bytes.len()) };
        let end = bytes.iter().position(|&x| x == 0).unwrap_or(bytes.len());
        std::str::from_utf8(&bytes[..end]).unwrap_or_default()
    }
}

/// All calls run synchronously on the window thread. Return false from
/// attach or frame for a fatal error, or call [`crate::window_close`] to quit.
pub trait Handler {
    /// May run repeatedly as Android replaces its native surface.
    fn attach(&mut self, _surface: Surface<'_>) -> bool {
        true
    }

    /// Paired with a successful attach. Release surface-dependent resources here.
    fn detach(&mut self) {}

    /// Present the application's own buffer. Call [`crate::request_animation_frame`]
    /// for continuous motion.
    fn frame(&mut self, surface: Surface<'_>, input: Input<'_>) -> bool;

    /// Receives resume and pause instead of forwarding them to [`Self::event`].
    /// On Android these are independent of surface attachment.
    fn lifecycle(&mut self, _event: Lifecycle) {}

    /// Runs before input folding. Return false to consume a droppable event.
    /// See [`crate::event`] for safe accessors.
    fn event(&mut self, _event: &crate::Event) -> bool {
        true
    }
}

struct State<'a> {
    handler: RefCell<&'a mut dyn Handler>,
    panics: RefCell<Vec<Box<dyn Any + Send>>>,
}

impl State<'_> {
    // SAFETY: all callbacks below are registered by Window::run for one
    // synchronous run. The state stays alive and callbacks are thread-affine.
    unsafe fn call<T>(user: *mut c_void, fallback: T, f: impl FnOnce(&mut dyn Handler) -> T) -> T {
        let state = unsafe { &*user.cast::<Self>() };
        if !state.panics.borrow().is_empty() {
            return fallback;
        }
        state.invoke(fallback, f)
    }

    // Teardown still runs after a failed frame so the renderer can release
    // borrowed handles before the platform destroys the native window.
    fn invoke<T>(&self, fallback: T, f: impl FnOnce(&mut dyn Handler) -> T) -> T {
        // Native window controls can synchronously dispatch another event.
        // Let that event pass through without aliasing the active handler.
        let Ok(mut handler) = self.handler.try_borrow_mut() else {
            return fallback;
        };
        match catch_unwind(AssertUnwindSafe(|| f(*handler))) {
            Ok(value) => value,
            Err(payload) => {
                // Never drop a user-supplied panic payload inside an FFI callback.
                self.panics.borrow_mut().push(payload);
                crate::window_close();
                fallback
            }
        }
    }
}

unsafe extern "C" fn attach(
    user: *mut c_void,
    surface: *const sys::portico_window_surface,
) -> bool {
    unsafe { State::call(user, false, |h| h.attach(Surface(&*surface))) }
}

unsafe extern "C" fn detach(user: *mut c_void) {
    unsafe { &*user.cast::<State<'_>>() }.invoke((), |h| h.detach())
}

unsafe extern "C" fn frame(
    user: *mut c_void,
    surface: *const sys::portico_window_surface,
    input: *const sys::portico_window_input,
) -> bool {
    unsafe { State::call(user, false, |h| h.frame(Surface(&*surface), Input(&*input))) }
}

unsafe extern "C" fn on_event(
    event: *mut sys::portico_window_event,
    user: *mut c_void,
) -> Disposition {
    // SAFETY: the native loop owns the event and borrows State for this call.
    let event = unsafe { crate::Event::from_raw(&*event) };
    // Pause, like detach, must still run during teardown after a panic.
    match crate::event::lifecycle(event) {
        Some(Lifecycle::Resumed) => unsafe {
            State::call(user, (), |h| h.lifecycle(Lifecycle::Resumed))
        },
        Some(Lifecycle::Paused) => {
            unsafe { &*user.cast::<State<'_>>() }.invoke((), |h| h.lifecycle(Lifecycle::Paused))
        }
        None => {
            if !unsafe { State::call(user, true, |h| h.event(event)) } {
                return Disposition::PORTICO_WINDOW_EVENT_DROP;
            }
        }
    }
    Disposition::PORTICO_WINDOW_EVENT_PASS
}

/// Entry point for the native event loop.
pub struct Window;

impl Window {
    /// Run on the platform's window thread until close or failure. On Android,
    /// bind the NativeActivity first (handled by `portico_android::main!`).
    /// A callback panic resumes unwinding after the native loop returns.
    pub fn run(config: Config<'_>, handler: &mut dyn Handler) -> Result<(), RunError> {
        let title = CString::new(config.title).map_err(|_| RunError::InteriorNul)?;
        let app_id = config
            .app_id
            .map(CString::new)
            .transpose()
            .map_err(|_| RunError::InteriorNul)?;
        let state = State {
            handler: RefCell::new(handler),
            panics: RefCell::new(Vec::new()),
        };
        let opts = sys::portico_window_opts {
            title: title.as_ptr(),
            app_id: app_id.as_ref().map_or(std::ptr::null(), |s| s.as_ptr()),
            width: config.width,
            height: config.height,
            dark: config.dark,
            log_raw: config.log_raw,
            client_side_decorations: config.client_side_decorations,
            on_event: Some(on_event),
            user: std::ptr::from_ref(&state).cast_mut().cast(),
            attach: Some(attach),
            detach: Some(detach),
            frame: Some(frame),
            ..Default::default()
        };
        // SAFETY: all borrowed strings and state remain live for the entire
        // synchronous call. C never uses these callbacks after it returns.
        let status = unsafe { sys::portico_window_run(&opts) };
        if let Some(payload) = state.panics.into_inner().into_iter().next() {
            resume_unwind(payload);
        }
        match status {
            0 => Ok(()),
            code => Err(RunError::Native(code)),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[derive(Default)]
    struct Client {
        calls: Vec<&'static str>,
        fail: bool,
    }

    impl Handler for Client {
        fn attach(&mut self, surface: Surface<'_>) -> bool {
            assert_eq!(surface.pixel_size(), (300, 200));
            assert!(matches!(surface.handles(), Handles::Wayland { .. }));
            self.calls.push("attach");
            true
        }

        fn lifecycle(&mut self, event: Lifecycle) {
            self.calls.push(match event {
                Lifecycle::Resumed => "resume",
                Lifecycle::Paused => "pause",
            });
        }

        fn event(&mut self, _: &crate::Event) -> bool {
            self.calls.push("event");
            false
        }

        fn frame(&mut self, surface: Surface<'_>, input: Input<'_>) -> bool {
            self.calls.push("frame");
            assert!(!self.fail, "frame failed");
            assert_eq!(surface.scale(), 2.0);
            assert_eq!(input.text(), "a");
            assert!(input.key_down(65));
            assert!(!input.key_down(-1));
            assert!(!input.key_down(292));
            assert_eq!(input.keys().len(), 1);
            true
        }

        fn detach(&mut self) {
            self.calls.push("detach");
            assert!(!self.fail, "secondary panic during teardown");
        }
    }

    #[test]
    fn native_callbacks_borrow_the_handler_and_input() {
        let mut client = Client::default();
        let state = State {
            handler: RefCell::new(&mut client),
            panics: RefCell::new(Vec::new()),
        };
        let user = std::ptr::from_ref(&state).cast_mut().cast();
        let surface = sys::portico_window_surface {
            width: 300,
            height: 200,
            scale: 2.0,
            kind: sys::portico_window_surface_kind::PORTICO_WINDOW_SURFACE_WAYLAND,
            ..Default::default()
        };
        let mut input = sys::portico_window_input {
            key_count: 1,
            ..Default::default()
        };
        input.key_state.down[2] = 2;
        input.text_utf8[0] = 97;
        let mut event = sys::portico_window_event::default();
        use sys::portico_window_event_type::*;
        unsafe {
            assert!(attach(user, &surface));
            event.type_ = PORTICO_WINDOW_EVENT_RESUMED;
            assert_eq!(
                on_event(&mut event, user),
                Disposition::PORTICO_WINDOW_EVENT_PASS
            );
            event.type_ = PORTICO_WINDOW_EVENT_KEY;
            assert_eq!(
                on_event(&mut event, user),
                Disposition::PORTICO_WINDOW_EVENT_DROP
            );
            assert!(frame(user, &surface, &input));
            event.type_ = PORTICO_WINDOW_EVENT_PAUSED;
            assert_eq!(
                on_event(&mut event, user),
                Disposition::PORTICO_WINDOW_EVENT_PASS
            );
            detach(user);
        }
        assert!(state.panics.borrow().is_empty());
        assert_eq!(
            client.calls,
            ["attach", "resume", "event", "frame", "pause", "detach"]
        );
    }

    #[test]
    fn nested_events_pass_through_and_panics_stop_dispatch() {
        let mut client = Client {
            fail: true,
            ..Default::default()
        };
        let state = State {
            handler: RefCell::new(&mut client),
            panics: RefCell::new(Vec::new()),
        };
        let user = std::ptr::from_ref(&state).cast_mut().cast();
        let mut event = sys::portico_window_event::default();
        unsafe {
            let guard = state.handler.borrow_mut();
            assert_eq!(
                on_event(&mut event, user),
                Disposition::PORTICO_WINDOW_EVENT_PASS
            );
            drop(guard);
            assert!(!frame(user, &Default::default(), &Default::default()));
            use sys::portico_window_event_type::*;
            for kind in [
                PORTICO_WINDOW_EVENT_KEY,
                PORTICO_WINDOW_EVENT_RESUMED,
                PORTICO_WINDOW_EVENT_PAUSED,
            ] {
                event.type_ = kind;
                assert_eq!(
                    on_event(&mut event, user),
                    Disposition::PORTICO_WINDOW_EVENT_PASS
                );
            }
            detach(user);
        }
        let panics = state.panics.into_inner();
        assert_eq!(panics.len(), 2);
        assert_eq!(panics[0].downcast_ref::<&str>(), Some(&"frame failed"));
        assert_eq!(client.calls, ["frame", "pause", "detach"]);
    }

    #[test]
    fn invalid_config_does_not_start_the_loop() {
        let mut client = Client::default();
        for config in [
            Config::new("Ti\0tle"),
            Config {
                app_id: Some("id\0x"),
                ..Default::default()
            },
        ] {
            assert_eq!(Window::run(config, &mut client), Err(RunError::InteriorNul));
        }
        assert!(client.calls.is_empty());
    }
}
