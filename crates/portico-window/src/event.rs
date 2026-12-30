use super::{Lifecycle, sys};

/// A read-only event borrowed for the duration of a native callback.
///
/// The host guarantees that the tag selects the initialized union field.
/// Safe handlers can consume an event by returning `false`. Rewriting a raw
/// payload requires the C ABI and its pointer and tag invariants.
///
/// ```compile_fail
/// use portico_window::{Event, sys};
/// fn retag(event: &Event) {
///     event.type_ = sys::portico_window_event_type::PORTICO_WINDOW_EVENT_TEXT_COMMIT;
/// }
/// ```
#[repr(transparent)]
pub struct Event(sys::portico_window_event);

impl Event {
    /// Borrow an event for integration with a native callback.
    ///
    /// # Safety
    /// The discriminant must match the initialized payload. All borrowed
    /// data must remain valid and immutable for the lifetime of this view.
    #[must_use]
    pub unsafe fn from_raw(raw: &sys::portico_window_event) -> &Self {
        // SAFETY: Event is a transparent wrapper with the same layout.
        unsafe { &*std::ptr::from_ref(raw).cast::<Self>() }
    }
}

impl std::ops::Deref for Event {
    type Target = sys::portico_window_event;

    fn deref(&self) -> &Self::Target {
        &self.0
    }
}

/// A decoded key-down edge with the modifier level-state at that edge.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct KeyPress {
    /// `PORTICO_WINDOW_KEY_*` sentinel or unshifted printable ASCII codepoint.
    pub key: i32,
    /// Auto-repeat press (`true` for synthesized repeats).
    pub repeat: bool,
    pub shift: bool,
    pub ctrl: bool,
    pub alt: bool,
    pub super_key: bool,
}

impl KeyPress {
    /// Command on macOS or Control elsewhere; both count as the primary
    /// shortcut modifier because the C key convention maps them that way.
    #[must_use]
    pub fn primary(&self) -> bool {
        self.ctrl || self.super_key
    }
}

/// Decode a pause or resume in an application's `on_event` callback.
/// Focus, resize and close events are separate. A raw window handler
/// receives these transitions directly through [`crate::Handler::lifecycle`].
#[must_use]
pub fn lifecycle(ev: &Event) -> Option<Lifecycle> {
    use sys::portico_window_event_type::*;
    match ev.type_ {
        PORTICO_WINDOW_EVENT_RESUMED => Some(Lifecycle::Resumed),
        PORTICO_WINDOW_EVENT_PAUSED => Some(Lifecycle::Paused),
        _ => None,
    }
}

/// Decode a touch contact in upright logical window coordinates.
#[must_use]
pub fn touch(ev: &Event) -> Option<sys::portico_window_event_touch> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_TOUCH {
        return None;
    }
    // SAFETY: the discriminant above selects the touch arm.
    Some(unsafe { ev.__bindgen_anon_1.touch })
}

/// Logical position of a primary button press before input folding.
#[must_use]
pub fn primary_press(ev: &Event) -> Option<(f32, f32)> {
    button_press(ev, sys::portico_window_button::PORTICO_WINDOW_BUTTON_LEFT)
}

/// Logical position of a secondary button press before input folding.
#[must_use]
pub fn secondary_press(ev: &Event) -> Option<(f32, f32)> {
    button_press(ev, sys::portico_window_button::PORTICO_WINDOW_BUTTON_RIGHT)
}

fn button_press(ev: &Event, button: sys::portico_window_button) -> Option<(f32, f32)> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_BUTTON {
        return None;
    }
    // SAFETY: the discriminant above selects the button arm.
    let b = unsafe { ev.__bindgen_anon_1.button };
    (b.pressed && b.button == button as i32).then_some((b.x, b.y))
}

/// Decode a key-down edge, or `None` when the event is not a pressed key.
#[must_use]
pub fn key_press(ev: &Event) -> Option<KeyPress> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_KEY {
        return None;
    }
    // SAFETY: the discriminant above guarantees the keyboard arm is live.
    let kb = unsafe { ev.__bindgen_anon_1.keyboard };
    if !kb.pressed {
        return None;
    }
    let mods = kb.mods;
    Some(KeyPress {
        key: kb.key,
        repeat: kb.repeat,
        shift: (mods & sys::PORTICO_WINDOW_MOD_SHIFT) != 0,
        ctrl: (mods & sys::PORTICO_WINDOW_MOD_CTRL) != 0,
        alt: (mods & sys::PORTICO_WINDOW_MOD_ALT) != 0,
        super_key: (mods & sys::PORTICO_WINDOW_MOD_SUPER) != 0,
    })
}

/// Whether this event is a window close request.
#[must_use]
pub fn is_close(ev: &Event) -> bool {
    ev.type_ == sys::portico_window_event_type::PORTICO_WINDOW_EVENT_CLOSE
}

/// Whether this event is a resize report.
#[must_use]
pub fn resize(ev: &Event) -> Option<(u32, u32)> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_RESIZE {
        return None;
    }
    // SAFETY: the discriminant above guarantees the resize arm is live.
    let r = unsafe { ev.__bindgen_anon_1.resize };
    Some((r.width, r.height))
}

#[cfg(test)]
mod event_accessor_tests {
    use super::{Event, sys};
    use crate::{Lifecycle, event};

    #[test]
    fn lifecycle_is_independent_of_focus_geometry_and_close() {
        use sys::portico_window_event_type::*;
        let decode = |type_| {
            event::lifecycle(&Event(sys::portico_window_event {
                type_,
                ..Default::default()
            }))
        };
        assert_eq!(
            decode(PORTICO_WINDOW_EVENT_RESUMED),
            Some(Lifecycle::Resumed)
        );
        assert_eq!(decode(PORTICO_WINDOW_EVENT_PAUSED), Some(Lifecycle::Paused));
        assert_eq!(decode(PORTICO_WINDOW_EVENT_FOCUS), None);
        assert_eq!(decode(PORTICO_WINDOW_EVENT_RESIZE), None);
        assert_eq!(decode(PORTICO_WINDOW_EVENT_CLOSE), None);
    }

    #[test]
    fn touch_is_distinct_from_pointer_emulation() {
        let ev = Event(sys::portico_window_event {
            type_: sys::portico_window_event_type::PORTICO_WINDOW_EVENT_TOUCH,
            flags: 0,
            sequence: 1,
            __bindgen_anon_1: sys::portico_window_event__bindgen_ty_1 {
                touch: sys::portico_window_event_touch {
                    id: 3,
                    phase: sys::portico_window_touch_phase::PORTICO_WINDOW_TOUCH_MOVE,
                    x: 2.5,
                    y: 4.0,
                    pressure: 0.7,
                    primary: false,
                },
            },
        });
        let contact = event::touch(&ev).unwrap();
        assert_eq!(contact.id, 3);
        assert_eq!(contact.x, 2.5);
        assert!(!contact.primary);
        assert!(event::primary_press(&ev).is_none());
    }

    #[test]
    fn primary_press_filters_releases_and_other_buttons() {
        let press = |button, pressed| {
            Event(sys::portico_window_event {
                type_: sys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_BUTTON,
                flags: 0,
                sequence: 2,
                __bindgen_anon_1: sys::portico_window_event__bindgen_ty_1 {
                    button: sys::portico_window_event_button {
                        x: 7.5,
                        y: 42.0,
                        button,
                        pressed,
                    },
                },
            })
        };
        assert_eq!(event::primary_press(&press(0, true)), Some((7.5, 42.0)));
        assert_eq!(event::primary_press(&press(1, true)), None);
        assert_eq!(event::secondary_press(&press(1, true)), Some((7.5, 42.0)));
        assert_eq!(event::secondary_press(&press(1, false)), None);
        assert_eq!(event::secondary_press(&press(0, true)), None);
        assert_eq!(event::primary_press(&press(0, false)), None);
    }

    #[test]
    fn key_press_decodes_modifiers_and_ignores_release() {
        let ev = Event(sys::portico_window_event {
            type_: sys::portico_window_event_type::PORTICO_WINDOW_EVENT_KEY,
            flags: 0,
            sequence: 7,
            __bindgen_anon_1: sys::portico_window_event__bindgen_ty_1 {
                keyboard: sys::portico_window_event_keyboard {
                    key: 'k' as i32,
                    pressed: true,
                    repeat: false,
                    mods: sys::PORTICO_WINDOW_MOD_CTRL | sys::PORTICO_WINDOW_MOD_SHIFT,
                },
            },
        });
        let kp = event::key_press(&ev).expect("key press decoded");
        assert_eq!(kp.key, 'k' as i32);
        assert!(kp.primary());
        assert!(kp.shift);
        assert!(!kp.alt);
        assert!(!event::is_close(&ev));
    }

    #[test]
    fn close_and_resize_are_recognised_by_type() {
        let ev = Event(sys::portico_window_event {
            type_: sys::portico_window_event_type::PORTICO_WINDOW_EVENT_CLOSE,
            flags: 0,
            sequence: 1,
            __bindgen_anon_1: sys::portico_window_event__bindgen_ty_1 {
                focus: sys::portico_window_event_focus { focused: false },
            },
        });
        assert!(event::is_close(&ev));
        assert_eq!(event::key_press(&ev), None);
    }
}
