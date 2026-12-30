//! Independent gamepad polling. Diff the IDs between two snapshots to detect
//! connections and disconnections. Reset any application controls associated
//! with a missing ID. Do not index by enumeration order.
//!
//! ```no_run
//! # #[cfg(not(target_os = "android"))] {
//! use portico_gamepad::{Button, Gamepads};
//! let mut pads = Gamepads::open().expect("gamepad backend");
//! for pad in pads.poll() {
//!     if pad.pressed(Button::Start) {
//!         println!("start on controller {}", pad.id);
//!     }
//! }
//! # }
//! ```

#![deny(unsafe_op_in_unsafe_fn)]

use std::ptr::NonNull;

pub use portico_gamepad_sys as sys;
use sys::portico_gamepad_button as NativeButton;

/// Digital controls. Face buttons are identified by position.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(u32)]
pub enum Button {
    South = NativeButton::PORTICO_GAMEPAD_SOUTH as u32,
    East = NativeButton::PORTICO_GAMEPAD_EAST as u32,
    West = NativeButton::PORTICO_GAMEPAD_WEST as u32,
    North = NativeButton::PORTICO_GAMEPAD_NORTH as u32,
    LeftShoulder = NativeButton::PORTICO_GAMEPAD_LEFT_SHOULDER as u32,
    RightShoulder = NativeButton::PORTICO_GAMEPAD_RIGHT_SHOULDER as u32,
    Select = NativeButton::PORTICO_GAMEPAD_SELECT as u32,
    Start = NativeButton::PORTICO_GAMEPAD_START as u32,
    LeftStick = NativeButton::PORTICO_GAMEPAD_LEFT_STICK as u32,
    RightStick = NativeButton::PORTICO_GAMEPAD_RIGHT_STICK as u32,
    Up = NativeButton::PORTICO_GAMEPAD_UP as u32,
    Down = NativeButton::PORTICO_GAMEPAD_DOWN as u32,
    Left = NativeButton::PORTICO_GAMEPAD_LEFT as u32,
    Right = NativeButton::PORTICO_GAMEPAD_RIGHT as u32,
    Guide = NativeButton::PORTICO_GAMEPAD_GUIDE as u32,
}

/// One connection's state. Sticks range from -1 to +1 (+Y up), triggers
/// from 0 to 1. A quick tap can have both pressed and released edges.
/// Windows XInput reports only changes visible at the sampling rate.
#[derive(Debug, Clone, Copy, Default)]
#[repr(transparent)]
pub struct State(sys::portico_gamepad_state);

impl From<sys::portico_gamepad_state> for State {
    fn from(state: sys::portico_gamepad_state) -> Self {
        Self(state)
    }
}

impl std::ops::Deref for State {
    type Target = sys::portico_gamepad_state;
    fn deref(&self) -> &Self::Target {
        &self.0
    }
}

impl State {
    pub fn held(&self, button: Button) -> bool {
        self.0.held & button as u32 != 0
    }
    pub fn pressed(&self, button: Button) -> bool {
        self.0.pressed & button as u32 != 0
    }
    pub fn released(&self, button: Button) -> bool {
        self.0.released & button as u32 != 0
    }
}

/// Owns controller handles on one thread.
pub struct Gamepads(NonNull<sys::portico_gamepad_manager>);

impl Gamepads {
    /// Open the desktop backend. An empty snapshot is normal when there
    /// are no accessible controllers.
    #[cfg(not(target_os = "android"))]
    pub fn open() -> Option<Self> {
        // SAFETY: Desktop backends accept default options.
        NonNull::new(unsafe { sys::portico_gamepad_open(std::ptr::null()) }).map(Self)
    }

    /// Open the Android provider on the glue thread. Forward input using
    /// [Self::android_input] on that same thread.
    ///
    /// # Safety
    /// The JavaVM pointer from ANativeActivity must remain valid for this
    /// manager's lifetime.
    #[cfg(target_os = "android")]
    pub unsafe fn open_android(vm: *mut std::ffi::c_void) -> Option<Self> {
        let opts = sys::portico_gamepad_opts { android_vm: vm };
        // SAFETY: Native code copies the VM pointer guaranteed by the caller.
        NonNull::new(unsafe { sys::portico_gamepad_open(&opts) }).map(Self)
    }

    /// Feed one input event from the Android looper, returning whether the
    /// event was consumed.
    ///
    /// # Safety
    /// The pointer must be a live AInputEvent borrowed during dispatch.
    #[cfg(target_os = "android")]
    pub unsafe fn android_input(&mut self, event: *const std::ffi::c_void) -> bool {
        // SAFETY: The input event is borrowed only during this call.
        unsafe { sys::portico_gamepad_android_input(self.0.as_ptr(), event.cast()) }
    }

    /// Release held Android controls on focus, input queue or surface loss.
    /// Connection IDs survive. Pending presses and axis values are cleared.
    #[cfg(target_os = "android")]
    pub fn android_cancel(&mut self) {
        // SAFETY: exclusive access on the manager thread.
        unsafe { sys::portico_gamepad_android_cancel(self.0.as_ptr()) }
    }

    /// Refresh connected devices and consume button edges since the last poll.
    /// The snapshot is borrowed from the manager and does not allocate.
    pub fn poll(&mut self) -> &[State] {
        // SAFETY: Exclusive access serializes all controller operations.
        let view = unsafe { sys::portico_gamepad_poll(self.0.as_ptr()) };
        // SAFETY: For a live manager, states points at a fixed array of
        // initialized entries. State is transparent over the native state.
        // Exclusive borrowing prevents another poll or drop until released.
        unsafe { std::slice::from_raw_parts(view.states.cast(), view.count) }
    }
}

impl Drop for Gamepads {
    fn drop(&mut self) {
        // SAFETY: The manager is uniquely owned by this value.
        unsafe { sys::portico_gamepad_close(self.0.as_ptr()) };
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn an_edge_is_independent_of_current_state() {
        let pad = State(sys::portico_gamepad_state {
            pressed: Button::Start as u32,
            released: Button::Start as u32,
            ..Default::default()
        });
        assert!(pad.pressed(Button::Start) && pad.released(Button::Start));
        assert!(!pad.held(Button::Start));
        assert!(!pad.pressed(Button::South));
    }

    #[test]
    #[cfg(target_os = "android")]
    fn android_manager_requires_a_vm() {
        let opts = sys::portico_gamepad_opts {
            android_vm: std::ptr::null_mut(),
        };
        // SAFETY: Both calls exercise the C API's missing-VM rejection.
        // No fabricated JavaVM is passed to the backend.
        unsafe {
            assert!(sys::portico_gamepad_open(std::ptr::null()).is_null());
            assert!(sys::portico_gamepad_open(&opts).is_null());
        }
    }

    #[test]
    #[cfg(not(target_os = "android"))]
    fn live_manager_snapshot_has_unique_ids() {
        let mut pads = Gamepads::open().unwrap();
        let snapshot = pads.poll();
        for (index, pad) in snapshot.iter().enumerate() {
            assert_ne!(pad.id, 0);
            assert!(snapshot[..index].iter().all(|other| pad.id != other.id));
        }
    }
}
