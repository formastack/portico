//! Android NativeActivity binding, visible content rectangle and Back navigation.

use std::ffi::c_void;

use crate::sys;

/// Opaque NDK `native_app_glue` application handle passed into `android_main`.
pub use crate::sys::android_app;

/// Optional callback invoked on the `native_app_glue` looper during
/// `APP_CMD_SAVE_STATE`, mirroring `portico_window_android_opts::save_state`.
///
/// The returned pointer must remain valid for an immediate copy after return,
/// before the next application callback. Empty or oversized snapshots are
/// omitted. See [`MAX_STATE_SIZE`].
pub type SaveStateCallback =
    unsafe extern "C" fn(size: *mut usize, user: *mut c_void) -> *const c_void;

/// Portico's byte limit for transient per-Activity snapshots.
pub const MAX_STATE_SIZE: usize = sys::PORTICO_WINDOW_ANDROID_MAX_STATE_SIZE as usize;

/// Options passed to [`bind`], mirroring `portico_window_android_opts`.
#[derive(Debug, Clone, Copy)]
pub struct BindOpts {
    /// Optional `APP_CMD_SAVE_STATE` serializer callback.
    pub save_state: Option<SaveStateCallback>,
    /// Input callback before Android keyboard/touch translation. Return true to consume.
    pub on_input: Option<unsafe extern "C" fn(*mut c_void, *const sys::AInputEvent) -> bool>,
    /// Cancel held input when the looper stops receiving events. May repeat.
    pub on_input_cancel: Option<unsafe extern "C" fn(*mut c_void)>,
    /// Opaque pointer forwarded to all callbacks.
    pub user: *mut c_void,
    /// Opt in only if all host resources can be recreated by a fresh `start`
    /// callback after `stop`. At most one device restart is permitted per run.
    pub recover_device: bool,
}

impl Default for BindOpts {
    fn default() -> Self {
        Self {
            save_state: None,
            on_input: None,
            on_input_cancel: None,
            user: std::ptr::null_mut(),
            recover_device: false,
        }
    }
}

/// Visible content rectangle in upright logical pixels (inside system bars,
/// display cutouts, and the soft keyboard).
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct ContentRect {
    pub x: f32,
    pub y: f32,
    pub w: f32,
    pub h: f32,
}

/// Bind the NDK `native_app_glue` handle before entering the window loop.
///
/// # Safety
/// - Must be called on the `android_main` thread (thread-local binding).
/// - `app` must point to the live `struct android_app` passed to `android_main`,
///   and must remain valid until the Portico window loop returns.
/// - If any callback is set, `opts.user` must remain valid for any
///   invocation during the run, and the callback must not unwind across C FFI.
pub unsafe fn bind(app: *mut android_app, opts: BindOpts) {
    let raw = sys::portico_window_android_opts {
        app,
        save_state: opts.save_state,
        on_input: opts.on_input,
        on_input_cancel: opts.on_input_cancel,
        user: opts.user,
        recover_device: opts.recover_device,
    };
    unsafe { sys::portico_window_android_bind(&raw) };
}

/// Clear a previously installed Android binding before starting a run.
pub fn unbind() {
    unsafe { sys::portico_window_android_bind(std::ptr::null()) };
}

/// Route committed system Back gestures to Escape press and release events.
///
/// Call from the window thread with `PorticoActivity`. Enable while the app
/// can navigate back and disable at its root to restore system navigation.
/// The soft keyboard keeps priority. Repeating the same value is inexpensive.
/// Returns `false` outside the loop, without the bridge or on a posting error.
#[must_use]
pub fn set_back_as_escape(enabled: bool) -> bool {
    unsafe { sys::portico_window_android_set_back_as_escape(enabled) }
}

/// Prevent automatic screen timeout while the activity is visible.
/// Call on the window thread. Pause clears the request, so reapply on
/// resumed frames. Returns false outside the loop or if enabling while
/// paused or closing. Repeating the same value is inexpensive.
#[must_use]
pub fn set_keep_screen_on(enabled: bool) -> bool {
    unsafe { sys::portico_window_android_set_keep_screen_on(enabled) }
}

/// Hide system bars until a transient swipe or an explicit restore.
/// Uses PorticoActivity. Same thread and pause policy as [set_keep_screen_on].
/// Returns false when the bridge cannot post a change.
#[must_use]
pub fn set_immersive(enabled: bool) -> bool {
    unsafe { sys::portico_window_android_set_immersive(enabled) }
}

/// Query NativeActivity's visible content rectangle in upright logical pixels.
///
/// Returns `None` until the OS reports a non-empty rectangle, or outside a live window.
#[must_use]
pub fn content_rect() -> Option<ContentRect> {
    let mut rect = sys::portico_window_rect {
        x: 0.0,
        y: 0.0,
        w: 0.0,
        h: 0.0,
    };
    if unsafe { sys::portico_window_android_content_rect(&mut rect) } {
        Some(ContentRect {
            x: rect.x,
            y: rect.y,
            w: rect.w,
            h: rect.h,
        })
    } else {
        None
    }
}
