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

    /// Apply only the transitions reported by this poll, in the same order
    /// as [Self::button_updates]. A held button without edges yields nothing.
    /// Use this for toggles that must wait for a fresh press after input
    /// resumes. The iterator owns its values and does not allocate.
    pub fn button_edges(&self, button: Button) -> impl Iterator<Item = bool> + use<> {
        let changed = self.pressed(button) || self.released(button);
        self.button_updates(button).filter(move |_| changed)
    }

    /// Button states to apply in order when synchronizing a control each poll.
    ///
    /// Always ends with [Self::held], even if the button hasn't changed.
    /// When both edges were reported, the opposite state comes first.
    /// A tap yields `[true, false]` and a release followed by another press
    /// yields `[false, true]`. Edge bits cannot count repeated taps.
    ///
    /// The iterator owns its values and does not allocate.
    pub fn button_updates(&self, button: Button) -> impl Iterator<Item = bool> + use<> {
        let held = self.held(button);
        let both = self.pressed(button) && self.released(button);
        both.then_some(!held).into_iter().chain([held])
    }
}

/// Map a trigger sample to a button without changing the raw axis.
///
/// Press at or above `press`, release at or below `release`, and keep
/// `was_held` between the thresholds. Track this separately for each trigger
/// and connection, starting with `false`. Invalid samples outside `0..=1`,
/// non-finite values or thresholds violating `0 <= release < press <= 1`
/// return `false`.
#[must_use]
pub fn trigger_held(value: f32, was_held: bool, press: f32, release: f32) -> bool {
    (0.0..=1.0).contains(&value)
        && 0.0 <= release
        && release < press
        && press <= 1.0
        && (value >= press || (was_held && value > release))
}

/// Controller hardware family inferred from USB/Bluetooth vendor metadata.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum ControllerKind {
    Generic,
    Xbox,
    PlayStation,
    Nintendo,
}

impl ControllerKind {
    fn from_raw(raw: sys::portico_gamepad_kind) -> Self {
        use sys::portico_gamepad_kind::*;
        match raw {
            PORTICO_GAMEPAD_KIND_XBOX => Self::Xbox,
            PORTICO_GAMEPAD_KIND_PLAYSTATION => Self::PlayStation,
            PORTICO_GAMEPAD_KIND_NINTENDO => Self::Nintendo,
            PORTICO_GAMEPAD_KIND_GENERIC => Self::Generic,
        }
    }
}

/// Static metadata for a connected controller.
#[derive(Clone, Debug, Eq, PartialEq)]
pub struct ControllerInfo {
    pub id: u32,
    pub vendor_id: u16,
    pub product_id: u16,
    pub kind: ControllerKind,
    pub has_rumble: bool,
    pub name: String,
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

    /// Query static device metadata for a currently connected controller ID.
    #[must_use]
    pub fn info(&self, id: u32) -> Option<ControllerInfo> {
        let mut raw = sys::portico_gamepad_info::default();
        // SAFETY: self owns a live manager and raw is writable.
        if !unsafe { sys::portico_gamepad_get_info(self.0.as_ptr(), id, &mut raw) } {
            return None;
        }
        // SAFETY: C NUL-terminates raw.name within its fixed array.
        let bytes = unsafe {
            std::slice::from_raw_parts(raw.name.as_ptr().cast::<u8>(), raw.name.len())
        };
        let end = bytes.iter().position(|&b| b == 0).unwrap_or(bytes.len());
        Some(ControllerInfo {
            id: raw.id,
            vendor_id: raw.vendor_id,
            product_id: raw.product_id,
            kind: ControllerKind::from_raw(raw.kind),
            has_rumble: raw.has_rumble,
            name: String::from_utf8_lossy(&bytes[..end]).into_owned(),
        })
    }

    /// Trigger or stop dual-motor haptic feedback (`0.0..=1.0` intensities).
    /// Passing `duration_ms == 0` or zero intensities stops active rumble.
    pub fn rumble(
        &mut self,
        id: u32,
        low_frequency: f32,
        high_frequency: f32,
        duration_ms: u32,
    ) -> bool {
        let opts = sys::portico_gamepad_rumble_opts {
            id,
            low_frequency,
            high_frequency,
            duration_ms,
        };
        // SAFETY: exclusive access on the manager thread; opts is borrowed for the call.
        unsafe { sys::portico_gamepad_rumble(self.0.as_ptr(), &opts) }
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
    fn triggers_retain_state_between_distinct_thresholds() {
        let mut held = false;
        for (value, expected) in [
            (0.49, false),
            (0.50, true),
            (0.49, true),
            (0.41, true),
            (0.40, false),
            (0.41, false),
        ] {
            held = trigger_held(value, held, 0.5, 0.4);
            assert_eq!(held, expected);
        }
        assert!(trigger_held(1.0, false, 1.0, 0.0));
        assert!(!trigger_held(0.0, true, 1.0, 0.0));
    }

    #[test]
    fn invalid_trigger_samples_or_thresholds_release_the_button() {
        for value in [f32::NAN, f32::INFINITY, -0.01, 1.01] {
            assert!(!trigger_held(value, true, 0.5, 0.4));
            assert!(!trigger_held(1.0, true, value, 0.4));
            assert!(!trigger_held(1.0, true, 0.5, value));
        }
        assert!(!trigger_held(1.0, true, 0.4, 0.4));
        assert!(!trigger_held(1.0, true, 0.4, 0.5));
    }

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
    fn button_updates_sync_unchanged_controls_and_single_edges() {
        let pad = State::from(sys::portico_gamepad_state {
            held: Button::South as u32 | Button::West as u32,
            pressed: Button::West as u32,
            released: Button::East as u32,
            ..Default::default()
        });
        assert!(pad.button_updates(Button::South).eq([true]));
        assert!(pad.button_updates(Button::North).eq([false]));
        assert!(pad.button_updates(Button::West).eq([true]));
        assert!(pad.button_updates(Button::East).eq([false]));
    }

    #[test]
    fn button_edges_skip_unchanged_controls_and_preserve_edge_order() {
        let both = Button::South as u32 | Button::Start as u32;
        let pad = State::from(sys::portico_gamepad_state {
            held: Button::LeftStick as u32 | Button::West as u32 | Button::Start as u32,
            pressed: both | Button::West as u32,
            released: both | Button::East as u32,
            ..Default::default()
        });
        assert!(pad.button_edges(Button::LeftStick).eq([]));
        assert!(pad.button_edges(Button::North).eq([]));
        assert!(pad.button_edges(Button::West).eq([true]));
        assert!(pad.button_edges(Button::East).eq([false]));
        assert!(pad.button_edges(Button::South).eq([true, false]));
        assert!(pad.button_edges(Button::Start).eq([false, true]));
    }

    #[test]
    fn button_updates_preserve_a_tap_and_a_release_then_press() {
        let both = Button::South as u32 | Button::Start as u32;
        let pad = State::from(sys::portico_gamepad_state {
            held: Button::Start as u32,
            pressed: both,
            released: both,
            ..Default::default()
        });
        assert!(pad.button_updates(Button::South).eq([true, false]));
        assert!(pad.button_updates(Button::Start).eq([false, true]));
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
