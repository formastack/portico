use std::ffi::{CStr, OsStr, c_char, c_void};
use std::os::unix::ffi::OsStrExt;
use std::path::PathBuf;

use crate::activity::{Activity, save_state};
pub use portico_platform::AppDirs;
pub use portico_window as window;
use window::android;

/// Export the NativeActivity entry points from the application cdylib.
/// Pass `recover_device = true` only if the application can repeat its
/// graphics start/stop callbacks after a device loss.
/// Use `main!(run, with_activity)` to receive a borrowed [`Activity`]
/// as a second argument for snapshots and optional gamepad input.
///
/// ```no_run
/// use portico_android::AppDirs;
/// use portico_android::window::{Config, Handler, Input, RunError, Surface, Window};
///
/// struct Timer;
/// impl Handler for Timer {
///     fn frame(&mut self, surface: Surface<'_>, input: Input<'_>) -> bool {
///         // Draw to the borrowed native surface with your renderer.
///         true
///     }
/// }
///
/// portico_android::main!(run);
///
/// fn run(dirs: AppDirs) -> Result<(), RunError> {
///     let _database = dirs.data().join("history.sqlite3");
///     Window::run(Config::new("Timer"), &mut Timer)
/// }
/// ```
#[macro_export]
macro_rules! main {
    ($entry:path $(,)?) => {
        $crate::main!($entry, recover_device = false);
    };
    ($entry:path, recover_device = $recover:expr $(,)?) => {
        $crate::main!(@export |dirs, _| $entry(dirs), $recover);
    };
    ($entry:path, with_activity $(,)?) => {
        $crate::main!($entry, with_activity, recover_device = false);
    };
    ($entry:path, with_activity, recover_device = $recover:expr $(,)?) => {
        $crate::main!(@export $entry, $recover);
    };
    (@export $entry:expr, $recover:expr) => {
        const _: () = {
            #[unsafe(export_name = "ANativeActivity_onCreate")]
            unsafe extern "C" fn portico_ffi_create(
                activity: *mut ::core::ffi::c_void,
                saved: *mut ::core::ffi::c_void,
                size: usize,
            ) {
                // SAFETY: Android supplies the NativeActivity and its saved state.
                unsafe { $crate::portico_android_create(activity, saved, size) };
            }

            #[unsafe(export_name = "android_main")]
            unsafe extern "C" fn portico_ffi_start(app: *mut $crate::window::android::android_app) {
                const RECOVER: bool = $recover;
                let entry: fn($crate::AppDirs, &$crate::Activity) -> _ = $entry;
                // SAFETY: Only called on the native_app_glue thread with its live app.
                unsafe { $crate::run(app, RECOVER, entry) };
            }
        };
    };
}

unsafe extern "C" {
    #[doc(hidden)]
    pub fn portico_android_create(activity: *mut c_void, saved: *mut c_void, size: usize);
    fn portico_android_restored_state(
        app: *mut android::android_app,
        size: *mut usize,
    ) -> *const u8;
    #[cfg(feature = "gamepad")]
    fn portico_android_java_vm(app: *mut android::android_app) -> *mut c_void;
    fn portico_android_dirs(
        app: *mut android::android_app,
        cache: *mut u16,
        length: *mut usize,
    ) -> *const c_char;
    fn portico_android_finish(app: *mut android::android_app);
    fn __android_log_write(priority: i32, tag: *const c_char, msg: *const c_char) -> i32;
}

#[cfg(feature = "gamepad")]
#[derive(Default)]
pub(crate) struct Controllers {
    vm: *mut c_void,
    pads: std::cell::RefCell<Option<portico_gamepad::Gamepads>>,
}

#[cfg(feature = "gamepad")]
impl Activity {
    /// Start forwarding controller input on resume or release the manager
    /// on pause. Repeating the same setting preserves live connections.
    /// Returns false if opening fails or a poll is in progress.
    #[must_use]
    pub fn set_gamepads_enabled(&self, enabled: bool) -> bool {
        let Ok(mut pads) = self.controllers.pads.try_borrow_mut() else {
            return false;
        };
        if !enabled {
            *pads = None;
            return true;
        }
        if pads.is_none() && !self.controllers.vm.is_null() {
            // SAFETY: Android owns the process VM throughout this entry call.
            *pads = unsafe { portico_gamepad::Gamepads::open_android(self.controllers.vm) };
        }
        pads.is_some()
    }

    /// Inspect one borrowed snapshot without allocating. Button edges are
    /// consumed once. Returns None if disabled or called during a poll.
    pub fn poll_gamepads<T>(&self, read: impl FnOnce(&[portico_gamepad::State]) -> T) -> Option<T> {
        let mut pads = self.controllers.pads.try_borrow_mut().ok()?;
        Some(read(pads.as_mut()?.poll()))
    }
}

#[cfg(feature = "gamepad")]
unsafe extern "C" fn input(user: *mut c_void, event: *const window::sys::AInputEvent) -> bool {
    // SAFETY: both arguments are borrowed on the glue thread for dispatch.
    let activity = unsafe { &*user.cast::<Activity>() };
    let Ok(mut pads) = activity.controllers.pads.try_borrow_mut() else {
        return false;
    };
    pads.as_mut()
        .is_some_and(|p| unsafe { p.android_input(event.cast()) })
}

#[cfg(feature = "gamepad")]
unsafe extern "C" fn cancel_input(user: *mut c_void) {
    // SAFETY: the binding borrows this Activity for the synchronous loop.
    let activity = unsafe { &*user.cast::<Activity>() };
    if let Ok(mut pads) = activity.controllers.pads.try_borrow_mut() {
        if let Some(pads) = pads.as_mut() {
            pads.android_cancel();
        }
    }
}

impl Activity {
    // The callbacks share one pointer borrowed for the synchronous window run.
    fn binding(&self, recover_device: bool) -> android::BindOpts {
        android::BindOpts {
            user: self.user(),
            save_state: Some(save_state),
            #[cfg(feature = "gamepad")]
            on_input: Some(input),
            #[cfg(feature = "gamepad")]
            on_input_cancel: Some(cancel_input),
            recover_device,
            #[cfg(not(feature = "gamepad"))]
            on_input: None,
            #[cfg(not(feature = "gamepad"))]
            on_input_cancel: None,
        }
    }
}

struct Binding;

impl Drop for Binding {
    fn drop(&mut self) {
        android::unbind();
    }
}

/// # Safety
/// Only call once, as the first operation of the NDK glue thread, with
/// its own live app. Do not retain the app pointer beyond this call.
#[doc(hidden)]
pub unsafe fn run<E: std::fmt::Display>(
    app: *mut android::android_app,
    recover_device: bool,
    entry: fn(AppDirs, &Activity) -> Result<(), E>,
) {
    let mut cache = [0_u16; 4096];
    let mut len = cache.len();
    // SAFETY: the helper writes at most len units and borrows the Activity's path.
    let raw = unsafe { portico_android_dirs(app, cache.as_mut_ptr(), &mut len) };
    let dirs = if raw.is_null() {
        None
    } else {
        // SAFETY: the NDK owns this terminated path for the Activity lifetime.
        let files = OsStr::from_bytes(unsafe { CStr::from_ptr(raw) }.to_bytes());
        String::from_utf16(&cache[..len]).ok().and_then(|cache| {
            AppDirs::from_paths(files.into(), files.into(), PathBuf::from(cache)).ok()
        })
    };
    if let Some(dirs) = dirs {
        let mut size = 0;
        // SAFETY: no looper command has run yet. Copy before entering user code.
        let bytes = unsafe { portico_android_restored_state(app, &mut size) };
        let activity = unsafe { Activity::restore(bytes, size) };
        #[cfg(feature = "gamepad")]
        let activity = {
            let mut activity = activity;
            activity.controllers.vm = unsafe { portico_android_java_vm(app) };
            activity
        };
        let opts = activity.binding(recover_device);
        // SAFETY: the synchronous entry cannot outlive this glue thread.
        unsafe { android::bind(app, opts) };
        let binding = Binding;
        let result = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
            let _binding = binding;
            if let Err(error) = entry(dirs, &activity) {
                report(&format!("Portico startup or window loop failed: {error}"));
            }
        }));
        if let Err(payload) = result {
            // A user-supplied panic payload can panic again in Drop. Keep
            // the FFI boundary intact and always finish the Activity.
            std::mem::forget(payload);
            report("Portico application panicked");
        }
    } else {
        report("Cannot resolve private Android directories");
    }
    // SAFETY: the glue app remains valid until android_main returns.
    unsafe { portico_android_finish(app) };
}

fn report(message: &str) {
    let message = std::ffi::CString::new(message).unwrap_or_default();
    // SAFETY: both strings are terminated and borrowed only during the call.
    unsafe { __android_log_write(6, c"Portico".as_ptr(), message.as_ptr()) };
}

// Both packaged examples use with_activity. Compile the directories-only
// entry in the Android test binary to check its higher-ranked callback too.
#[cfg(test)]
mod tests {
    use super::{Activity, AppDirs};

    crate::main!(start);

    #[test]
    fn shared_binding_preserves_snapshots_and_recovery_options() {
        let activity = unsafe { Activity::restore(std::ptr::null(), 0) };
        let opts = activity.binding(true);
        assert!(opts.recover_device);
        assert!(!activity.binding(false).recover_device);
        assert_eq!(opts.on_input.is_some(), cfg!(feature = "gamepad"));
        assert_eq!(opts.on_input_cancel.is_some(), opts.on_input.is_some());
        #[cfg(feature = "gamepad")]
        {
            // A missing VM leaves forwarding disabled without affecting saves.
            assert!(!activity.set_gamepads_enabled(true));
            assert!(activity.poll_gamepads(|_| ()).is_none());
            unsafe { opts.on_input_cancel.unwrap()(opts.user) };
            assert!(activity.set_gamepads_enabled(false));
        }
        activity.set_saved_state(&[1, 42]).unwrap();
        let mut size = 0;
        let bytes = unsafe { opts.save_state.unwrap()(&mut size, opts.user) };
        assert_eq!(size, 2);
        assert_eq!(
            unsafe { std::slice::from_raw_parts(bytes.cast::<u8>(), size) },
            [1, 42]
        );
    }

    fn start(dirs: AppDirs) -> std::io::Result<()> {
        dirs.create_all()
    }
}
