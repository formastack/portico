use std::{cell::RefCell, ffi::c_void, io, ptr};

#[cfg(target_os = "android")]
use crate::window::android::MAX_STATE_SIZE;
// Host tests exercise the same boundary without linking an Android SDK.
#[cfg(not(target_os = "android"))]
const MAX_STATE_SIZE: usize = 64 * 1024;

/// Services borrowed on the NativeActivity looper for a single entry call.
/// Obtain this with `portico_android::main!(run, with_activity)`.
pub struct Activity {
    state: RefCell<Vec<u8>>,
    #[cfg(all(target_os = "android", feature = "gamepad"))]
    pub(crate) controllers: crate::entry::Controllers,
}

impl Activity {
    // SAFETY: non-null bytes within the budget are readable until this copy
    // completes. Never borrow the glue allocation across APP_CMD_RESUME.
    pub(crate) unsafe fn restore(bytes: *const u8, size: usize) -> Self {
        let state = if bytes.is_null() || size == 0 || size > MAX_STATE_SIZE {
            Vec::new()
        } else {
            unsafe { std::slice::from_raw_parts(bytes, size) }.to_vec()
        };
        Self {
            state: RefCell::new(state),
            #[cfg(all(target_os = "android", feature = "gamepad"))]
            controllers: Default::default(),
        }
    }

    /// Copy the current snapshot. Initially this is the state supplied by
    /// Android, or empty for a fresh Activity or an oversized restore.
    /// Validate the application's version and contents before using it.
    #[must_use]
    pub fn saved_state(&self) -> Vec<u8> {
        self.state.borrow().clone()
    }

    /// Replace the snapshot for the next Android save. Call when transient
    /// state changes. Empty bytes clear it. Oversized input returns
    /// InvalidInput and leaves the previous snapshot intact.
    ///
    /// Keep snapshots small, versioned and free of secrets. Android may
    /// never request a save. Write durable data to private storage separately.
    pub fn set_saved_state(&self, bytes: &[u8]) -> io::Result<()> {
        if bytes.len() > MAX_STATE_SIZE {
            return Err(io::Error::new(
                io::ErrorKind::InvalidInput,
                "Activity state exceeds Portico's size limit",
            ));
        }
        let mut state = self.state.borrow_mut();
        state.clear();
        state.extend_from_slice(bytes);
        Ok(())
    }

    pub(crate) fn user(&self) -> *mut c_void {
        ptr::from_ref(self).cast_mut().cast()
    }
}

// SAFETY: Portico borrows the Activity on its glue thread for this entire
// synchronous run. C copies the bytes before dispatching any more callbacks.
pub(crate) unsafe extern "C" fn save_state(size: *mut usize, user: *mut c_void) -> *const c_void {
    let activity = unsafe { &*user.cast::<Activity>() };
    let state = activity.state.borrow();
    unsafe { *size = state.len() };
    if state.is_empty() {
        ptr::null()
    } else {
        state.as_ptr().cast()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn snapshot(activity: &Activity) -> Vec<u8> {
        let mut len = usize::MAX;
        let bytes = unsafe { save_state(&mut len, activity.user()) };
        if len == 0 {
            assert!(bytes.is_null());
            return Vec::new();
        }
        unsafe { std::slice::from_raw_parts(bytes.cast::<u8>(), len) }.to_vec()
    }

    #[test]
    fn restore_and_repeated_saves_own_their_bytes_per_activity() {
        let mut incoming = vec![1, 0, 255];
        let first = unsafe { Activity::restore(incoming.as_ptr(), incoming.len()) };
        incoming.fill(0);
        let second = unsafe { Activity::restore(ptr::null(), 0) };
        assert_eq!(first.saved_state(), [1, 0, 255]);
        assert_eq!(snapshot(&first), [1, 0, 255]);
        assert!(snapshot(&second).is_empty());
        first.set_saved_state(&incoming).unwrap();
        incoming.fill(2);
        let saved = snapshot(&first);
        assert_eq!(saved, [0, 0, 0]);
        let recreated = unsafe { Activity::restore(saved.as_ptr(), saved.len()) };
        first.set_saved_state(&[]).unwrap();
        assert!(snapshot(&first).is_empty());
        assert_eq!(recreated.saved_state(), saved);
        assert!(snapshot(&second).is_empty());
    }

    #[test]
    fn invalid_restore_is_empty_and_an_oversized_update_preserves_the_snapshot() {
        let bytes = vec![42; MAX_STATE_SIZE + 1];
        let activity = unsafe { Activity::restore(bytes.as_ptr(), bytes.len()) };
        assert!(snapshot(&activity).is_empty());
        assert!(
            unsafe { Activity::restore(ptr::null(), 4) }
                .saved_state()
                .is_empty()
        );
        let full = &bytes[..MAX_STATE_SIZE];
        activity.set_saved_state(full).unwrap();
        assert_eq!(
            activity.set_saved_state(&bytes).unwrap_err().kind(),
            io::ErrorKind::InvalidInput
        );
        assert_eq!(snapshot(&activity), full);
        assert_eq!(
            unsafe { Activity::restore(full.as_ptr(), full.len()) }.saved_state(),
            full
        );
    }
}
