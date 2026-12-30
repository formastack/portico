//! Android entry point for a Portico application built as a Rust cdylib.
//!
//! Call [`main!`] once at module scope. The entry function receives owned
//! private directories on the NDK glue thread and starts the application loop.
//! Keep startup brief so the looper can process the first Activity commands.

#![cfg(target_os = "android")]
#![deny(unsafe_op_in_unsafe_fn)]

use std::ffi::{CStr, OsStr, c_char, c_void};
use std::os::unix::ffi::OsStrExt;
use std::path::PathBuf;

pub use portico_app as app;
use portico_app::window::android;
pub use portico_platform::AppDirs;

/// Export the NativeActivity entry points from the application cdylib.
/// Pass `recover_device = true` only if the application can repeat its
/// graphics start/stop callbacks after a device loss.
///
/// ```no_run
/// use portico_android::{AppDirs, app::{Application, Config, RunError}};
///
/// portico_android::main!(run);
///
/// fn run(dirs: AppDirs) -> Result<(), RunError> {
///     let _database = dirs.data().join("history.sqlite3");
///     Application::builder(Config::new("Timer")?).run(|_frame, _input| {})
/// }
/// ```
#[macro_export]
macro_rules! main {
    ($entry:path $(,)?) => {
        $crate::main!($entry, recover_device = false);
    };
    ($entry:path, recover_device = $recover:expr $(,)?) => {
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
            unsafe extern "C" fn portico_ffi_start(
                app: *mut $crate::app::window::android::android_app,
            ) {
                const RECOVER: bool = $recover;
                let entry = $entry;
                // SAFETY: Only called on the native_app_glue thread with its live app.
                unsafe { $crate::run(app, RECOVER, entry) };
            }
        };
    };
}

unsafe extern "C" {
    #[doc(hidden)]
    pub fn portico_android_create(activity: *mut c_void, saved: *mut c_void, size: usize);
    fn portico_android_dirs(
        app: *mut android::android_app,
        cache: *mut u16,
        length: *mut usize,
    ) -> *const c_char;
    fn portico_android_finish(app: *mut android::android_app);
    fn __android_log_write(priority: i32, tag: *const c_char, msg: *const c_char) -> i32;
}

/// # Safety
/// Only call once, as the first operation of the NDK glue thread, with
/// its own live app. Do not retain the app pointer beyond this call.
#[doc(hidden)]
pub unsafe fn run<E: std::fmt::Display>(
    app: *mut android::android_app,
    recover_device: bool,
    entry: fn(AppDirs) -> Result<(), E>,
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
        let opts = android::BindOpts {
            recover_device,
            ..Default::default()
        };
        // SAFETY: the synchronous entry cannot outlive this glue thread.
        unsafe { android::bind(app, opts) };
        let result = entry(dirs);
        android::unbind();
        if let Err(error) = result {
            report(&format!("Portico startup or window loop failed: {error}"));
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
