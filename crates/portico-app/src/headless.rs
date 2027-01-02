//! Portable, deterministic headless application driver for semantic UI
//! automation and visual verification in Rust.
//!
//! Wraps `portico_app_headless_*` and `portico_render_headless_*` so Rust
//! applications and integration tests can drive full `portico_app` lifecycles
//! (CPU canvas or Vulkan offscreen GPU surface) without an OS display server,
//! compositor, or `.ppm` file I/O.

use std::ffi::{CStr, CString};
use std::os::raw::c_void;

use optics_gfx::sys::optics_gfx_result;
use portico_render_sys as rsys;
use portico_ui::{A11yNode, A11yRole, Frame, Input, Rect};
use portico_window::sys as wsys;

use crate::callbacks::{
    AnnounceFn, BuildFn, Callbacks, EventFn, FeedbackFn, RecordFn, StartFn, State, StopFn,
};
use crate::{Config, RecordHost, StartHost, StopHost, sys};
use std::rc::Rc;

const DEFAULT_DT: f32 = 1.0 / 60.0;

/// Options controlling the headless backing surface.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct HeadlessConfig {
    /// Device-pixel ratio (`<= 0.0` defaults to `1.0`).
    pub scale: f32,
    /// `false` = deterministic CPU canvas; `true` = real Vulkan offscreen surface.
    pub gpu: bool,
}

impl Default for HeadlessConfig {
    fn default() -> Self {
        Self {
            scale: 1.0,
            gpu: false,
        }
    }
}

impl HeadlessConfig {
    /// CPU-backed deterministic headless session (zero Vulkan dependency).
    #[must_use]
    pub fn cpu() -> Self {
        Self::default()
    }

    /// Vulkan offscreen GPU-backed headless session.
    #[must_use]
    pub fn gpu() -> Self {
        Self {
            scale: 1.0,
            gpu: true,
        }
    }

    /// Set the initial HiDPI scale factor.
    #[must_use]
    pub fn with_scale(mut self, scale: f32) -> Self {
        self.scale = scale;
        self
    }
}

/// Errors returned by [`HeadlessApp`].
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum HeadlessError {
    /// Underlying `optics_gfx_result` failure code.
    Gfx(optics_gfx_result),
    /// A semantic widget lookup failed to find a matching node.
    WidgetNotFound { role: A11yRole, name: String },
    /// A located semantic widget had zero or negative layout bounds.
    EmptyBounds { role: A11yRole, name: String },
    /// Input text contained an interior NUL byte.
    InteriorNul,
    /// Backing pixel dimensions were zero or invalid.
    InvalidGeometry,
}

impl std::fmt::Display for HeadlessError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            HeadlessError::Gfx(rc) => write!(f, "Portico headless call failed: {rc:?}"),
            HeadlessError::WidgetNotFound { role, name } => {
                write!(f, "semantic widget not found: role={role:?} name={name:?}")
            }
            HeadlessError::EmptyBounds { role, name } => {
                write!(
                    f,
                    "semantic widget has empty layout bounds: role={role:?} name={name:?}"
                )
            }
            HeadlessError::InteriorNul => write!(f, "text payload contains an interior NUL byte"),
            HeadlessError::InvalidGeometry => write!(f, "headless surface has invalid pixel size"),
        }
    }
}

impl std::error::Error for HeadlessError {}

fn check_gfx(rc: optics_gfx_result) -> Result<(), HeadlessError> {
    if rc == optics_gfx_result::OPTICS_GFX_OK {
        Ok(())
    } else {
        Err(HeadlessError::Gfx(rc))
    }
}

/// Fluent builder for [`HeadlessApp`] supporting optional `on_start`,
/// `on_stop`, `on_record`, `on_event`, `on_feedback`, and `on_announce`
/// lifecycle callbacks.
pub struct HeadlessAppBuilder<'a> {
    config: Config,
    headless: HeadlessConfig,
    start: Option<StartFn<'a>>,
    stop: Option<StopFn<'a>>,
    record: Option<RecordFn<'a>>,
    on_event: Option<EventFn<'a>>,
    on_feedback: Option<FeedbackFn<'a>>,
    on_announce: Option<AnnounceFn<'a>>,
}

impl<'a> HeadlessAppBuilder<'a> {
    /// Start configuring a headless application session.
    #[must_use]
    pub fn new(config: Config, headless: HeadlessConfig) -> Self {
        Self {
            config,
            headless,
            start: None,
            stop: None,
            record: None,
            on_event: None,
            on_feedback: None,
            on_announce: None,
        }
    }

    /// Install a pre-fold event interception hook (ADR-0107). Return `true` to
    /// pass the event to the UI fold, or `false` to drop it.
    #[must_use]
    pub fn on_event(mut self, f: impl FnMut(&portico_window::Event) -> bool + 'a) -> Self {
        self.on_event = Some(Box::new(f));
        self
    }

    /// Install a one-shot startup hook invoked before the first frame.
    #[must_use]
    pub fn on_start(mut self, f: impl FnMut(StartHost<'_>) -> bool + 'a) -> Self {
        self.start = Some(Box::new(f));
        self
    }

    /// Install a shutdown hook invoked before GPU/UI teardown.
    #[must_use]
    pub fn on_stop(mut self, f: impl FnMut(StopHost<'_>) + 'a) -> Self {
        self.stop = Some(Box::new(f));
        self
    }

    /// Install a host canvas display-list recorder (ADR-0127).
    #[must_use]
    pub fn on_record(mut self, f: impl FnMut(RecordHost<'_>) + 'a) -> Self {
        self.record = Some(Box::new(f));
        self
    }

    /// Install a semantic interaction feedback sink (ADR-0213).
    #[must_use]
    pub fn on_feedback(mut self, f: impl FnMut(crate::FeedbackEvent) + 'a) -> Self {
        self.on_feedback = Some(Box::new(f));
        self
    }

    /// Install a live-region announcement sink (ADR-0191).
    #[must_use]
    pub fn on_announce(mut self, f: impl FnMut(&str, crate::AnnouncementPriority) + 'a) -> Self {
        self.on_announce = Some(Box::new(f));
        self
    }

    /// Create the headless session and step one initial frame so the semantic
    /// accessibility tree and rendered pixels are immediately ready.
    pub fn start(
        self,
        build: impl FnMut(&mut Frame<'_>, &Input) + 'a,
    ) -> Result<HeadlessApp<'a>, HeadlessError> {
        HeadlessApp::create_inner(self, Box::new(build))
    }
}

/// A deterministic, in-process headless `portico_app` session with semantic
/// Playwright-style UI driving and direct RGBA8 pixel readback.
pub struct HeadlessApp<'a> {
    raw: *mut sys::portico_app_headless,
    state: Rc<State<'a>>,
    scale: f32,
}

impl<'a> HeadlessApp<'a> {
    /// Start a fluent [`HeadlessAppBuilder`].
    #[must_use]
    pub fn builder(config: Config, headless: HeadlessConfig) -> HeadlessAppBuilder<'a> {
        HeadlessAppBuilder::new(config, headless)
    }

    /// Create a headless application with a `build` callback and step one
    /// initial frame.
    pub fn new(
        config: Config,
        headless: HeadlessConfig,
        build: impl FnMut(&mut Frame<'_>, &Input) + 'a,
    ) -> Result<Self, HeadlessError> {
        HeadlessAppBuilder::new(config, headless).start(build)
    }

    fn create_inner(
        builder: HeadlessAppBuilder<'a>,
        build: BuildFn<'a>,
    ) -> Result<Self, HeadlessError> {
        let HeadlessAppBuilder {
            config,
            headless,
            start,
            stop,
            record,
            on_event,
            on_feedback,
            on_announce,
        } = builder;
        // Rc keeps callback storage at a stable address across moves of the
        // session. The C host only borrows it until headless_destroy returns.
        let state = Rc::new(State::new(
            config,
            Callbacks {
                build,
                start,
                stop,
                record,
                prepare: None,
                on_event,
                on_feedback,
                on_announce,
            },
            None,
        ));

        let hl_opts = sys::portico_app_headless_opts {
            app: state.opts(),
            scale: if headless.scale.is_finite() && headless.scale > 0.0 {
                headless.scale
            } else {
                1.0
            },
            gpu: headless.gpu,
        };

        let mut raw: *mut sys::portico_app_headless = std::ptr::null_mut();
        let rc = unsafe { sys::portico_app_headless_create(&hl_opts, &mut raw) };
        if rc != optics_gfx_result::OPTICS_GFX_OK || raw.is_null() {
            state.rethrow();
            return Err(HeadlessError::Gfx(rc));
        }

        let mut app = Self {
            raw,
            state,
            scale: hl_opts.scale,
        };
        app.state.rethrow();
        app.step(DEFAULT_DT)?;
        Ok(app)
    }

    fn window_raw(&self) -> *mut rsys::portico_render_headless {
        unsafe { sys::portico_app_headless_window(self.raw) }
    }

    /// Advance the application by one deterministic frame.
    pub fn step(&mut self, dt_seconds: f32) -> Result<(), HeadlessError> {
        let rc = unsafe { sys::portico_app_headless_step(self.raw, dt_seconds) };
        self.state.rethrow();
        check_gfx(rc)
    }

    /// Advance `count` consecutive frames.
    pub fn step_frames(&mut self, count: usize, dt_seconds: f32) -> Result<(), HeadlessError> {
        for _ in 0..count {
            self.step(dt_seconds)?;
        }
        Ok(())
    }

    /// Current device-pixel scale factor.
    #[must_use]
    pub fn scale(&self) -> f32 {
        self.scale
    }

    /// Walk the active frame's semantic accessibility tree in pre-order.
    #[must_use]
    pub fn accessibility_nodes(&self) -> Vec<A11yNode> {
        unsafe extern "C" fn visit(
            s: *const wsys::portico_window_semantics,
            bounds: wsys::portico_window_rect,
            id: wsys::portico_window_node_id,
            parent: wsys::portico_window_node_id,
            user: *mut c_void,
        ) {
            if s.is_null() || user.is_null() {
                return;
            }
            let out = unsafe { &mut *(user as *mut Vec<A11yNode>) };
            let sem = unsafe { &*s };
            let opt_str = |ptr: *const std::os::raw::c_char| -> Option<String> {
                if ptr.is_null() {
                    None
                } else {
                    Some(
                        unsafe { CStr::from_ptr(ptr) }
                            .to_string_lossy()
                            .into_owned(),
                    )
                }
            };
            out.push(A11yNode {
                id,
                parent,
                role: A11yRole::from_u32(sem.role as u32),
                name: opt_str(sem.name),
                value: opt_str(sem.value),
                description: opt_str(sem.description),
                flags: sem.flags,
                bounds: Rect {
                    x: bounds.x,
                    y: bounds.y,
                    w: bounds.w,
                    h: bounds.h,
                },
            });
        }

        let mut nodes = Vec::new();
        unsafe {
            rsys::portico_render_headless_a11y_walk(
                self.window_raw(),
                Some(visit),
                (&mut nodes as *mut Vec<A11yNode>).cast(),
            );
        }
        nodes
    }

    /// Locate the first semantic node matching `role` (`A11yRole::None` matches
    /// any role) and exact `name`.
    #[must_use]
    pub fn find(&self, role: A11yRole, name: &str) -> Option<A11yNode> {
        self.accessibility_nodes().into_iter().find(|node| {
            (role == A11yRole::None || node.role == role) && node.name.as_deref() == Some(name)
        })
    }

    /// Locate the first semantic node with the given `role`, regardless of name.
    #[must_use]
    pub fn find_by_role(&self, role: A11yRole) -> Option<A11yNode> {
        self.accessibility_nodes()
            .into_iter()
            .find(|node| node.role == role)
    }

    fn push_raw_event(&mut self, ev: &wsys::portico_window_event) -> bool {
        let ok = unsafe { rsys::portico_render_headless_push_event(self.window_raw(), ev) };
        self.state.rethrow();
        ok
    }

    /// Synthesize a realistic pointer move + left button down + left button up
    /// at logical coordinates `(x, y)`.
    pub fn click_at(&mut self, x: f32, y: f32) -> Result<(), HeadlessError> {
        let mut move_ev: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        move_ev.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_MOVE;
        move_ev.__bindgen_anon_1.pointer = wsys::portico_window_event_pointer { x, y };
        self.push_raw_event(&move_ev);
        self.step(DEFAULT_DT)?;

        let mut down_ev: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        down_ev.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_BUTTON;
        down_ev.__bindgen_anon_1.button = wsys::portico_window_event_button {
            x,
            y,
            button: wsys::portico_window_button::PORTICO_WINDOW_BUTTON_LEFT as i32,
            pressed: true,
        };
        self.push_raw_event(&down_ev);
        self.step(DEFAULT_DT)?;

        let mut up_ev: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        up_ev.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_BUTTON;
        up_ev.__bindgen_anon_1.button = wsys::portico_window_event_button {
            x,
            y,
            button: wsys::portico_window_button::PORTICO_WINDOW_BUTTON_LEFT as i32,
            pressed: false,
        };
        self.push_raw_event(&up_ev);
        self.step(DEFAULT_DT)
    }

    fn click_node(&mut self, node: A11yNode) -> Result<A11yNode, HeadlessError> {
        if node.bounds.w <= 0.0 || node.bounds.h <= 0.0 {
            return Err(HeadlessError::EmptyBounds {
                role: node.role,
                name: node.name.unwrap_or_default(),
            });
        }
        let cx = node.bounds.x + node.bounds.w * 0.5;
        let cy = node.bounds.y + node.bounds.h * 0.5;
        self.click_at(cx, cy)?;
        Ok(node)
    }

    /// Locate a semantic widget by `(role, name)` and click its center.
    pub fn click(&mut self, role: A11yRole, name: &str) -> Result<A11yNode, HeadlessError> {
        let node = self
            .find(role, name)
            .ok_or_else(|| HeadlessError::WidgetNotFound {
                role,
                name: name.to_owned(),
            })?;
        self.click_node(node)
    }

    /// Commit UTF-8 text through the IME / text-commit event path and step one frame.
    pub fn type_text(&mut self, utf8: &str) -> Result<(), HeadlessError> {
        let c = CString::new(utf8).map_err(|_| HeadlessError::InteriorNul)?;
        let mut ev: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        ev.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_TEXT_COMMIT;
        ev.__bindgen_anon_1.text = wsys::portico_window_event_text {
            utf8: c.as_ptr(),
            len: c.as_bytes().len(),
        };
        self.push_raw_event(&ev);
        self.step(DEFAULT_DT)
    }

    /// Click a semantic input widget by `(role, name)` to focus it, then commit
    /// UTF-8 text into it.
    pub fn type_into(
        &mut self,
        role: A11yRole,
        name: &str,
        utf8: &str,
    ) -> Result<A11yNode, HeadlessError> {
        let node = self.click(role, name)?;
        self.type_text(utf8)?;
        Ok(node)
    }

    /// Click the first semantic input widget matching `role` to focus it, then
    /// commit UTF-8 text into it (useful for unlabeled text fields).
    pub fn type_into_role(
        &mut self,
        role: A11yRole,
        utf8: &str,
    ) -> Result<A11yNode, HeadlessError> {
        let node = self
            .find_by_role(role)
            .ok_or_else(|| HeadlessError::WidgetNotFound {
                role,
                name: String::new(),
            })?;
        let node = self.click_node(node)?;
        self.type_text(utf8)?;
        Ok(node)
    }

    /// Inject a key press + release with modifiers, stepping one frame after each edge.
    pub fn press_key(&mut self, key: i32, mods: u32) -> Result<(), HeadlessError> {
        let mut down: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        down.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_KEY;
        down.__bindgen_anon_1.keyboard = wsys::portico_window_event_keyboard {
            key,
            scancode: wsys::portico_window_scancode::PORTICO_WINDOW_SCANCODE_NONE,
            pressed: true,
            repeat: false,
            mods,
        };
        self.push_raw_event(&down);
        self.step(DEFAULT_DT)?;

        let mut up: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        up.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_KEY;
        up.__bindgen_anon_1.keyboard = wsys::portico_window_event_keyboard {
            key,
            scancode: wsys::portico_window_scancode::PORTICO_WINDOW_SCANCODE_NONE,
            pressed: false,
            repeat: false,
            mods,
        };
        self.push_raw_event(&up);
        self.step(DEFAULT_DT)
    }

    /// Invoke assistive-technology activation on a semantic node and step two frames.
    pub fn activate(&mut self, role: A11yRole, name: &str) -> Result<A11yNode, HeadlessError> {
        let node = self
            .find(role, name)
            .ok_or_else(|| HeadlessError::WidgetNotFound {
                role,
                name: name.to_owned(),
            })?;
        unsafe { rsys::portico_render_headless_a11y_activate(self.window_raw(), node.id) };
        self.step_frames(2, DEFAULT_DT)?;
        Ok(node)
    }

    /// Move keyboard focus to a semantic node and step one frame.
    pub fn focus(&mut self, role: A11yRole, name: &str) -> Result<A11yNode, HeadlessError> {
        let node = self
            .find(role, name)
            .ok_or_else(|| HeadlessError::WidgetNotFound {
                role,
                name: name.to_owned(),
            })?;
        unsafe { rsys::portico_render_headless_a11y_focus(self.window_raw(), node.id) };
        self.step(DEFAULT_DT)?;
        Ok(node)
    }

    /// Deliver a logical resize event and step one frame.
    pub fn resize(&mut self, width: u32, height: u32) -> Result<(), HeadlessError> {
        if width == 0 || height == 0 {
            return Err(HeadlessError::InvalidGeometry);
        }
        let mut ev: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        ev.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_RESIZE;
        ev.__bindgen_anon_1.resize = wsys::portico_window_event_resize { width, height };
        self.push_raw_event(&ev);
        self.step(DEFAULT_DT)
    }

    /// Deliver a HiDPI scale-change event and step one frame.
    pub fn set_scale(&mut self, scale: f32) -> Result<(), HeadlessError> {
        if !scale.is_finite() || scale <= 0.0 {
            return Err(HeadlessError::Gfx(
                optics_gfx_result::OPTICS_GFX_ERROR_INVALID_ARGUMENT,
            ));
        }
        let mut ev: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        ev.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_SCALE;
        ev.__bindgen_anon_1.scale = wsys::portico_window_event_scale { scale };
        if self.push_raw_event(&ev) {
            self.scale = scale;
        }
        self.step(DEFAULT_DT)
    }

    /// Deliver a compositor close request event and step one frame.
    pub fn request_close(&mut self) -> Result<(), HeadlessError> {
        let mut ev: wsys::portico_window_event = unsafe { std::mem::zeroed() };
        ev.type_ = wsys::portico_window_event_type::PORTICO_WINDOW_EVENT_CLOSE;
        self.push_raw_event(&ev);
        self.step(DEFAULT_DT)
    }

    /// Current physical pixel dimensions of the backing canvas/surface.
    #[must_use]
    pub fn pixel_size(&self) -> (u32, u32) {
        let (mut w, mut h) = (0u32, 0u32);
        let ok =
            unsafe { rsys::portico_render_headless_pixel_size(self.window_raw(), &mut w, &mut h) };
        if ok { (w, h) } else { (0, 0) }
    }

    /// Read back the most recently presented frame as tightly-packed RGBA8 bytes.
    pub fn read_pixels(&self) -> Result<Vec<u8>, HeadlessError> {
        let (w, h) = self.pixel_size();
        if w == 0 || h == 0 {
            return Err(HeadlessError::InvalidGeometry);
        }
        let byte_len = (w as usize)
            .checked_mul(h as usize)
            .and_then(|px| px.checked_mul(4))
            .ok_or(HeadlessError::InvalidGeometry)?;
        let mut buf = vec![0u8; byte_len];
        let rc = unsafe {
            rsys::portico_render_headless_read_pixels(
                self.window_raw(),
                buf.as_mut_ptr(),
                buf.len(),
            )
        };
        check_gfx(rc)?;
        Ok(buf)
    }

    /// Count how many RGBA8 pixels differ between `before` and `after` inside
    /// a logical `rect` scaled by `scale`.
    #[must_use]
    pub fn diff_rect(
        before: &[u8],
        after: &[u8],
        pixel_width: u32,
        pixel_height: u32,
        rect: Rect,
        scale: f32,
    ) -> usize {
        if pixel_width == 0
            || pixel_height == 0
            || !rect.x.is_finite()
            || !rect.y.is_finite()
            || !rect.w.is_finite()
            || !rect.h.is_finite()
        {
            return 0;
        }
        let expected = (pixel_width as usize)
            .saturating_mul(pixel_height as usize)
            .saturating_mul(4);
        if before.len() < expected || after.len() < expected {
            return 0;
        }
        let s = if scale.is_finite() && scale > 0.0 {
            scale
        } else {
            1.0
        };
        let x0 = (rect.x * s).floor().max(0.0) as u32;
        let y0 = (rect.y * s).floor().max(0.0) as u32;
        let x1 = ((rect.x + rect.w) * s)
            .ceil()
            .min(pixel_width as f32)
            .max(0.0) as u32;
        let y1 = ((rect.y + rect.h) * s)
            .ceil()
            .min(pixel_height as f32)
            .max(0.0) as u32;
        let mut changed = 0usize;
        for y in y0..y1 {
            for x in x0..x1 {
                let off = ((y as usize) * (pixel_width as usize) + (x as usize)) * 4;
                if before[off..off + 4] != after[off..off + 4] {
                    changed += 1;
                }
            }
        }
        changed
    }

    /// True once a close event or `Application::quit()` was processed.
    #[must_use]
    pub fn is_closed(&self) -> bool {
        unsafe { rsys::portico_render_headless_is_closed(self.window_raw()) }
    }

    /// Number of frames stepped so far.
    #[must_use]
    pub fn frame_count(&self) -> u64 {
        unsafe { rsys::portico_render_headless_frame_count(self.window_raw()) }
    }

    /// True if the most recent step produced a presented frame.
    #[must_use]
    pub fn last_presented(&self) -> bool {
        unsafe { rsys::portico_render_headless_last_presented(self.window_raw()) }
    }
}

impl Drop for HeadlessApp<'_> {
    fn drop(&mut self) {
        // SAFETY: destroy synchronously runs stop while state is still live.
        unsafe { sys::portico_app_headless_destroy(self.raw) };
        if !std::thread::panicking() {
            self.state.rethrow();
        }
    }
}

#[test]
fn app_filter_observes_repeated_pause_and_resume_without_a_new_surface() {
    use crate::window::{Lifecycle, event};
    use wsys::portico_window_event_type::*;

    let mut seen = Vec::new();
    let config = Config::new("Lifecycle").unwrap().size(64, 64);
    let mut app = HeadlessApp::builder(config, HeadlessConfig::cpu())
        .on_event(|ev| {
            if let Some(transition) = event::lifecycle(ev) {
                seen.push(transition);
            }
            false // The native loop must still accept these events.
        })
        .start(|_, _| {})
        .unwrap();
    for _ in 0..2 {
        for type_ in [
            PORTICO_WINDOW_EVENT_RESUMED,
            PORTICO_WINDOW_EVENT_FOCUS,
            PORTICO_WINDOW_EVENT_PAUSED,
        ] {
            assert!(app.push_raw_event(&wsys::portico_window_event {
                type_,
                ..Default::default()
            }));
        }
    }
    drop(app);
    assert_eq!(seen, [Lifecycle::Resumed, Lifecycle::Paused].repeat(2));
}
