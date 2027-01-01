//! Deterministic headless Optics render sessions (CPU or GPU offscreen).

use std::pin::Pin;

use crate::{
    CallbackState, Callbacks, EventFn, PrepareFn, PrepareHost, RecordFn, RecordHost, StartFn,
    StartHost, StopFn, StopHost, cb_event, cb_prepare, cb_record, cb_start, cb_stop, gfx, sys,
    window,
};

/// Configuration for [`HeadlessBuilder`].
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct HeadlessConfig {
    pub width: i32,
    pub height: i32,
    pub scale: f32,
    pub dark: bool,
    pub gpu: bool,
    pub no_clear: bool,
}

impl HeadlessConfig {
    #[must_use]
    pub fn cpu(width: i32, height: i32) -> Self {
        Self {
            width,
            height,
            scale: 1.0,
            dark: false,
            gpu: false,
            no_clear: false,
        }
    }

    #[must_use]
    pub fn gpu(width: i32, height: i32) -> Self {
        Self {
            gpu: true,
            ..Self::cpu(width, height)
        }
    }

    #[must_use]
    pub fn with_scale(mut self, scale: f32) -> Self {
        self.scale = scale;
        self
    }

    #[must_use]
    pub fn with_dark(mut self, dark: bool) -> Self {
        self.dark = dark;
        self
    }

    #[must_use]
    pub fn with_no_clear(mut self, no_clear: bool) -> Self {
        self.no_clear = no_clear;
        self
    }
}

/// Fluent builder for [`HeadlessRender`].
pub struct HeadlessBuilder<'a> {
    config: HeadlessConfig,
    start: Option<StartFn<'a>>,
    stop: Option<StopFn<'a>>,
    on_event: Option<EventFn<'a>>,
    prepare: Option<PrepareFn<'a>>,
    record: Option<RecordFn<'a>>,
}

impl<'a> HeadlessBuilder<'a> {
    #[must_use]
    pub fn new(config: HeadlessConfig) -> Self {
        Self {
            config,
            start: None,
            stop: None,
            on_event: None,
            prepare: None,
            record: None,
        }
    }

    #[must_use]
    pub fn on_start(mut self, f: impl FnMut(StartHost<'_>) -> bool + 'a) -> Self {
        self.start = Some(Box::new(f));
        self
    }

    #[must_use]
    pub fn on_stop(mut self, f: impl FnMut(StopHost<'_>) + 'a) -> Self {
        self.stop = Some(Box::new(f));
        self
    }

    #[must_use]
    pub fn on_event(mut self, f: impl FnMut(&window::Event) -> bool + 'a) -> Self {
        self.on_event = Some(Box::new(f));
        self
    }

    #[must_use]
    pub fn on_prepare(mut self, f: impl FnMut(PrepareHost<'_>) + 'a) -> Self {
        self.prepare = Some(Box::new(f));
        self
    }

    #[must_use]
    pub fn on_record(mut self, f: impl FnMut(RecordHost<'_>) + 'a) -> Self {
        self.record = Some(Box::new(f));
        self
    }

    pub fn build(self) -> Result<HeadlessRender<'a>, gfx::Error> {
        let has_start = self.start.is_some();
        let has_stop = self.stop.is_some();
        let has_event = self.on_event.is_some();
        let has_prepare = self.prepare.is_some();
        let has_record = self.record.is_some();
        let state = Box::pin(CallbackState::new(
            Callbacks {
                start: self.start,
                stop: self.stop,
                on_event: self.on_event,
                prepare: self.prepare,
                record: self.record,
            },
            Some(window::window_close),
        ));
        let desc = sys::portico_render_headless_desc {
            width: self.config.width,
            height: self.config.height,
            scale: self.config.scale,
            dark: self.config.dark,
            gpu: self.config.gpu,
            no_clear: self.config.no_clear,
            ui: std::ptr::null(),
            on_event: has_event.then_some(cb_event),
            start: has_start.then_some(cb_start),
            stop: has_stop.then_some(cb_stop),
            record: has_record.then_some(cb_record),
            prepare: has_prepare.then_some(cb_prepare),
            user: std::ptr::from_ref(&*state).cast_mut().cast(),
        };
        let mut raw = std::ptr::null_mut();
        // SAFETY: `state` is pinned and lives inside `HeadlessRender` past destroy.
        let rc = unsafe { sys::portico_render_headless_create(&desc, &mut raw) };
        state.rethrow();
        gfx::Error::check_raw(rc)?;
        Ok(HeadlessRender {
            raw,
            _state: state,
        })
    }
}

/// Owned deterministic headless render session.
pub struct HeadlessRender<'a> {
    raw: *mut sys::portico_render_headless,
    _state: Pin<Box<CallbackState<'a>>>,
}

impl HeadlessRender<'_> {
    pub fn step(&mut self, dt_seconds: f32) -> Result<(), gfx::Error> {
        // SAFETY: exclusive ownership of `self.raw`.
        let rc = unsafe { sys::portico_render_headless_step(self.raw, dt_seconds) };
        self._state.rethrow();
        gfx::Error::check_raw(rc)
    }

    #[must_use]
    pub fn pixel_size(&self) -> Option<(u32, u32)> {
        let (mut w, mut h) = (0, 0);
        // SAFETY: `self.raw` is live; output pointers are writable.
        unsafe { sys::portico_render_headless_pixel_size(self.raw, &mut w, &mut h) }
            .then_some((w, h))
    }

    pub fn read_pixels(&self, out_rgba: &mut [u8]) -> Result<(), gfx::Error> {
        // SAFETY: `out_rgba` has length `out_rgba.len()` bytes.
        let rc = unsafe {
            sys::portico_render_headless_read_pixels(
                self.raw,
                out_rgba.as_mut_ptr(),
                out_rgba.len(),
            )
        };
        gfx::Error::check_raw(rc)
    }

    pub fn push_event(&mut self, ev: &window::sys::portico_window_event) -> bool {
        // SAFETY: `self.raw` is exclusively owned and `ev` is valid for the call.
        let survived = unsafe { sys::portico_render_headless_push_event(self.raw, ev) };
        self._state.rethrow();
        survived
    }

    #[must_use]
    pub fn is_closed(&self) -> bool {
        unsafe { sys::portico_render_headless_is_closed(self.raw) }
    }

    #[must_use]
    pub fn frame_count(&self) -> u64 {
        unsafe { sys::portico_render_headless_frame_count(self.raw) }
    }

    #[must_use]
    pub fn last_presented(&self) -> bool {
        unsafe { sys::portico_render_headless_last_presented(self.raw) }
    }
}

impl Drop for HeadlessRender<'_> {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            // SAFETY: destroy before `_state` drops so `on_stop` sees live callbacks.
            unsafe { sys::portico_render_headless_destroy(self.raw) };
            self.raw = std::ptr::null_mut();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn cpu_headless_records_and_reads_back_pixels() {
        let mut session = HeadlessBuilder::new(HeadlessConfig::cpu(32, 32))
            .on_record(|mut host| {
                host.encoder()
                    .fill_rect(0.0, 0.0, 32.0, 32.0, gfx::rgba(40, 120, 220, 255));
            })
            .build()
            .expect("create CPU headless render");
        session.step(1.0 / 60.0).expect("step");
        assert_eq!(session.pixel_size(), Some((32, 32)));
        assert_eq!(session.frame_count(), 1);
        assert!(session.last_presented());
        let mut rgba = vec![0u8; 32 * 32 * 4];
        session.read_pixels(&mut rgba).expect("readback");
        assert_eq!(&rgba[..4], &[40, 120, 220, 255]);
    }

    #[test]
    fn gpu_headless_prepare_draws_directly_into_frame() {
        let mut prepared = 0u32;
        let Ok(mut session) =
            HeadlessBuilder::new(HeadlessConfig::gpu(32, 32).with_no_clear(true))
                .on_prepare(|mut host| {
                    prepared += 1;
                    let (frame, canvas, _device, _scale) = host.parts();
                    let session = canvas
                        .begin_session(
                            frame,
                            gfx::CanvasPassOptions {
                                clear: Some(gfx::rgba(200, 60, 80, 255)),
                                damage: Vec::new(),
                            },
                        )
                        .expect("canvas session");
                    session.end().expect("end canvas");
                })
                .build()
        else {
            return; // Skip gracefully when no Vulkan device is present.
        };
        session.step(1.0 / 60.0).expect("step");
        let mut rgba = vec![0u8; 32 * 32 * 4];
        session.read_pixels(&mut rgba).expect("readback");
        drop(session);
        assert_eq!(prepared, 1);
        assert!((i16::from(rgba[0]) - 200).abs() <= 2);
        assert!((i16::from(rgba[1]) - 60).abs() <= 2);
        assert!((i16::from(rgba[2]) - 80).abs() <= 2);
    }
}
