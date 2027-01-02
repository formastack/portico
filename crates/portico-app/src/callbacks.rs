//! One callback boundary for native and headless app sessions.
use crate::{
    AnnouncementPriority, Config, DevtoolsMode, FeedbackEvent, Frame, Input, PrepareHost,
    RecordHost, StartHost, StopHost, key_convention_raw, sys, window,
};
use std::cell::RefCell;
use std::ffi::{CStr, c_char, c_void};
use std::panic::{AssertUnwindSafe, catch_unwind, resume_unwind};
use window::sys as wsys;

pub(super) type BuildFn<'a> = Box<dyn FnMut(&mut Frame<'_>, &Input) + 'a>;
pub(super) type StartFn<'a> = Box<dyn FnMut(StartHost<'_>) -> bool + 'a>;
pub(super) type StopFn<'a> = Box<dyn FnMut(StopHost<'_>) + 'a>;
pub(super) type RecordFn<'a> = Box<dyn FnMut(RecordHost<'_>) + 'a>;
pub(super) type PrepareFn<'a> = Box<dyn FnMut(PrepareHost<'_>) + 'a>;
pub(super) type EventFn<'a> = Box<dyn FnMut(&window::Event) -> bool + 'a>;
pub(super) type FeedbackFn<'a> = Box<dyn FnMut(FeedbackEvent) + 'a>;
pub(super) type AnnounceFn<'a> = Box<dyn FnMut(&str, AnnouncementPriority) + 'a>;

pub(super) struct Callbacks<'a> {
    pub build: BuildFn<'a>,
    pub start: Option<StartFn<'a>>,
    pub stop: Option<StopFn<'a>>,
    pub record: Option<RecordFn<'a>>,
    pub prepare: Option<PrepareFn<'a>>,
    pub on_event: Option<EventFn<'a>>,
    pub on_feedback: Option<FeedbackFn<'a>>,
    pub on_announce: Option<AnnounceFn<'a>>,
}

pub(super) struct State<'a> {
    config: Config,
    callbacks: RefCell<Callbacks<'a>>,
    panics: RefCell<Vec<Box<dyn std::any::Any + Send>>>,
    quit: Option<fn()>,
}

impl<'a> State<'a> {
    pub fn new(config: Config, callbacks: Callbacks<'a>, quit: Option<fn()>) -> Self {
        Self {
            config,
            callbacks: RefCell::new(callbacks),
            panics: RefCell::new(Vec::new()),
            quit,
        }
    }

    // The caller keeps self and its config alive and stationary until the C
    // session ends. C calls every hook synchronously on the owning thread.
    pub fn opts(&self) -> sys::portico_app_opts {
        let hooks = self.callbacks.borrow();
        let config = &self.config;
        sys::portico_app_opts {
            title: config.title.as_ptr(),
            app_id: config.app_id.as_ptr(),
            width: config.width,
            height: config.height,
            dark: config.dark,
            log_raw: config.log_raw,
            no_clear: config.no_clear,
            client_side_decorations: config.client_side_decorations,
            on_event: hooks.on_event.is_some().then_some(event),
            start: hooks.start.is_some().then_some(start),
            stop: hooks.stop.is_some().then_some(stop),
            build: Some(build),
            record: hooks.record.is_some().then_some(record),
            prepare: hooks.prepare.is_some().then_some(prepare),
            user: std::ptr::from_ref(self).cast_mut().cast(),
            devtools: match config.devtools {
                DevtoolsMode::Off => sys::portico_app_devtools_mode::PORTICO_APP_DEVTOOLS_OFF,
                DevtoolsMode::Env => sys::portico_app_devtools_mode::PORTICO_APP_DEVTOOLS_ENV,
                DevtoolsMode::On => sys::portico_app_devtools_mode::PORTICO_APP_DEVTOOLS_ON,
            },
            announce: hooks.on_announce.is_some().then_some(announce),
            key_convention: key_convention_raw(config.key_convention),
            feedback: hooks.on_feedback.is_some().then_some(feedback),
        }
    }

    pub fn rethrow(&self) {
        let pending = self.panics.take();
        if let Some(payload) = pending.into_iter().next() {
            resume_unwind(payload);
        }
    }

    // SAFETY: user is the live pointer returned in opts(). Never form a
    // mutable reference directly from it. A window operation inside a hook
    // can synchronously dispatch another event before the hook returns.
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
            Ok(result) => result,
            Err(payload) => {
                // Retain even a second panic from stop until control returns
                // to Rust. Dropping a panic payload can run user code.
                self.panics.borrow_mut().push(payload);
                if let Some(quit) = self.quit {
                    quit();
                }
                fallback
            }
        }
    }
}

unsafe extern "C" fn event(
    ev: *mut wsys::portico_window_event,
    user: *mut c_void,
) -> wsys::portico_window_event_disposition {
    use wsys::portico_window_event_disposition::*;
    if ev.is_null() || user.is_null() {
        return PORTICO_WINDOW_EVENT_PASS;
    }
    // SAFETY: the native callback lends a valid tagged payload for this call.
    let pass = unsafe {
        State::call(user, true, |hooks| {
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

unsafe extern "C" fn build(
    ui: *mut sys::portico_ui,
    input: *const sys::portico_ui_input,
    user: *mut c_void,
) {
    unsafe {
        State::call(user, (), |hooks| {
            (hooks.build)(&mut Frame::from_raw(ui), Input::from_raw_ref(input));
        })
    };
}

unsafe extern "C" fn start(
    ui: *mut sys::portico_ui,
    device: *mut sys::optics_gfx_device,
    user: *mut c_void,
) -> bool {
    unsafe {
        State::call(user, false, |hooks| {
            hooks
                .start
                .as_mut()
                .is_none_or(|f| f(StartHost::from_raw(ui, device)))
        })
    }
}

unsafe extern "C" fn stop(
    ui: *mut sys::portico_ui,
    device: *mut sys::optics_gfx_device,
    user: *mut c_void,
) {
    // The stop hook must run even when an earlier callback failed.
    let state = unsafe { &*user.cast::<State<'_>>() };
    state.invoke((), |hooks| {
        if let Some(f) = &mut hooks.stop {
            f(unsafe { StartHost::from_raw(ui, device) });
        }
    });
}

unsafe extern "C" fn record(enc: *mut sys::optics_gfx_encoder, scale: f32, user: *mut c_void) {
    unsafe {
        State::call(user, (), |hooks| {
            if let Some(f) = &mut hooks.record {
                f(RecordHost::from_raw(enc, scale));
            }
        })
    };
}

unsafe extern "C" fn prepare(
    frame: *mut crate::gfx::sys::optics_gfx_frame,
    _canvas: *mut crate::gfx::sys::optics_gfx_canvas,
    device: *mut sys::optics_gfx_device,
    scale: f32,
    user: *mut c_void,
) {
    if frame.is_null() || device.is_null() || user.is_null() {
        return;
    }
    unsafe {
        State::call(user, (), |hooks| {
            if let Some(f) = &mut hooks.prepare {
                f(PrepareHost::from_raw(frame, device, scale));
            }
        })
    };
}

unsafe extern "C" fn feedback(ev: *const sys::portico_ui_feedback_event, user: *mut c_void) {
    if ev.is_null() || user.is_null() {
        return;
    }
    unsafe {
        State::call(user, (), |hooks| {
            if let Some(f) = &mut hooks.on_feedback {
                f(FeedbackEvent::from_raw(*ev));
            }
        })
    };
}

unsafe extern "C" fn announce(
    text: *const c_char,
    priority: sys::portico_ui_announcement_priority,
    user: *mut c_void,
) {
    if text.is_null() || user.is_null() {
        return;
    }
    unsafe {
        State::call(user, (), |hooks| {
            if let Some(f) = &mut hooks.on_announce {
                f(
                    &CStr::from_ptr(text).to_string_lossy(),
                    AnnouncementPriority::from_raw(priority),
                );
            }
        })
    };
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::cell::Cell;
    use wsys::portico_window_event_disposition::*;

    #[test]
    fn synchronous_redispatch_passes_without_aliasing_the_event_filter() {
        let count = Cell::new(0);
        // Model a native window control synchronously delivering another
        // event on this same thread during the outer filter call.
        let user = Cell::new(std::ptr::null_mut());
        let callbacks = Callbacks {
            build: Box::new(|_, _| {}),
            start: None,
            stop: None,
            record: None,
            prepare: None,
            on_event: Some(Box::new(|_| {
                count.set(count.get() + 1);
                let mut nested = wsys::portico_window_event::default();
                assert_eq!(
                    unsafe { event(&mut nested, user.get()) },
                    PORTICO_WINDOW_EVENT_PASS
                );
                false
            })),
            on_feedback: None,
            on_announce: None,
        };
        let state = State::new(Config::new("reentrant").unwrap(), callbacks, None);
        let opts = state.opts();
        user.set(opts.user);
        let mut ev = wsys::portico_window_event::default();
        for _ in 0..2 {
            assert_eq!(
                unsafe { opts.on_event.unwrap()(&mut ev, opts.user) },
                PORTICO_WINDOW_EVENT_DROP
            );
        }
        state.rethrow();
        assert_eq!(count.get(), 2);
    }
}
