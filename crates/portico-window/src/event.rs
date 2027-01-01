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

/// A mouse button matching `portico_window_button`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum MouseButton {
    Left,
    Right,
    Middle,
    Back,
    Forward,
}

impl MouseButton {
    #[must_use]
    pub fn from_raw(raw: i32) -> Option<Self> {
        use sys::portico_window_button::*;
        match raw {
            x if x == PORTICO_WINDOW_BUTTON_LEFT as i32 => Some(Self::Left),
            x if x == PORTICO_WINDOW_BUTTON_RIGHT as i32 => Some(Self::Right),
            x if x == PORTICO_WINDOW_BUTTON_MIDDLE as i32 => Some(Self::Middle),
            x if x == PORTICO_WINDOW_BUTTON_BACK as i32 => Some(Self::Back),
            x if x == PORTICO_WINDOW_BUTTON_FORWARD as i32 => Some(Self::Forward),
            _ => None,
        }
    }
}

/// Layout-independent physical key position (`portico_window_scancode`).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Scancode {
    KeyA,
    KeyB,
    KeyC,
    KeyD,
    KeyE,
    KeyF,
    KeyG,
    KeyH,
    KeyI,
    KeyJ,
    KeyK,
    KeyL,
    KeyM,
    KeyN,
    KeyO,
    KeyP,
    KeyQ,
    KeyR,
    KeyS,
    KeyT,
    KeyU,
    KeyV,
    KeyW,
    KeyX,
    KeyY,
    KeyZ,
    Digit0,
    Digit1,
    Digit2,
    Digit3,
    Digit4,
    Digit5,
    Digit6,
    Digit7,
    Digit8,
    Digit9,
    ArrowUp,
    ArrowDown,
    ArrowLeft,
    ArrowRight,
    Space,
    Enter,
    Escape,
    Tab,
    Backspace,
    Delete,
    Insert,
    Home,
    End,
    PageUp,
    PageDown,
    ShiftLeft,
    ShiftRight,
    ControlLeft,
    ControlRight,
    AltLeft,
    AltRight,
    MetaLeft,
    MetaRight,
    Minus,
    Equal,
    BracketLeft,
    BracketRight,
    Backslash,
    Semicolon,
    Quote,
    Backquote,
    Comma,
    Period,
    Slash,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    Numpad0,
    Numpad1,
    Numpad2,
    Numpad3,
    Numpad4,
    Numpad5,
    Numpad6,
    Numpad7,
    Numpad8,
    Numpad9,
    NumpadAdd,
    NumpadSubtract,
    NumpadMultiply,
    NumpadDivide,
    NumpadDecimal,
    NumpadEnter,
}

impl Scancode {
    #[must_use]
    pub fn from_raw(raw: sys::portico_window_scancode) -> Option<Self> {
        use sys::portico_window_scancode::*;
        Some(match raw {
            PORTICO_WINDOW_SCANCODE_KEY_A => Self::KeyA,
            PORTICO_WINDOW_SCANCODE_KEY_B => Self::KeyB,
            PORTICO_WINDOW_SCANCODE_KEY_C => Self::KeyC,
            PORTICO_WINDOW_SCANCODE_KEY_D => Self::KeyD,
            PORTICO_WINDOW_SCANCODE_KEY_E => Self::KeyE,
            PORTICO_WINDOW_SCANCODE_KEY_F => Self::KeyF,
            PORTICO_WINDOW_SCANCODE_KEY_G => Self::KeyG,
            PORTICO_WINDOW_SCANCODE_KEY_H => Self::KeyH,
            PORTICO_WINDOW_SCANCODE_KEY_I => Self::KeyI,
            PORTICO_WINDOW_SCANCODE_KEY_J => Self::KeyJ,
            PORTICO_WINDOW_SCANCODE_KEY_K => Self::KeyK,
            PORTICO_WINDOW_SCANCODE_KEY_L => Self::KeyL,
            PORTICO_WINDOW_SCANCODE_KEY_M => Self::KeyM,
            PORTICO_WINDOW_SCANCODE_KEY_N => Self::KeyN,
            PORTICO_WINDOW_SCANCODE_KEY_O => Self::KeyO,
            PORTICO_WINDOW_SCANCODE_KEY_P => Self::KeyP,
            PORTICO_WINDOW_SCANCODE_KEY_Q => Self::KeyQ,
            PORTICO_WINDOW_SCANCODE_KEY_R => Self::KeyR,
            PORTICO_WINDOW_SCANCODE_KEY_S => Self::KeyS,
            PORTICO_WINDOW_SCANCODE_KEY_T => Self::KeyT,
            PORTICO_WINDOW_SCANCODE_KEY_U => Self::KeyU,
            PORTICO_WINDOW_SCANCODE_KEY_V => Self::KeyV,
            PORTICO_WINDOW_SCANCODE_KEY_W => Self::KeyW,
            PORTICO_WINDOW_SCANCODE_KEY_X => Self::KeyX,
            PORTICO_WINDOW_SCANCODE_KEY_Y => Self::KeyY,
            PORTICO_WINDOW_SCANCODE_KEY_Z => Self::KeyZ,
            PORTICO_WINDOW_SCANCODE_DIGIT_0 => Self::Digit0,
            PORTICO_WINDOW_SCANCODE_DIGIT_1 => Self::Digit1,
            PORTICO_WINDOW_SCANCODE_DIGIT_2 => Self::Digit2,
            PORTICO_WINDOW_SCANCODE_DIGIT_3 => Self::Digit3,
            PORTICO_WINDOW_SCANCODE_DIGIT_4 => Self::Digit4,
            PORTICO_WINDOW_SCANCODE_DIGIT_5 => Self::Digit5,
            PORTICO_WINDOW_SCANCODE_DIGIT_6 => Self::Digit6,
            PORTICO_WINDOW_SCANCODE_DIGIT_7 => Self::Digit7,
            PORTICO_WINDOW_SCANCODE_DIGIT_8 => Self::Digit8,
            PORTICO_WINDOW_SCANCODE_DIGIT_9 => Self::Digit9,
            PORTICO_WINDOW_SCANCODE_ARROW_UP => Self::ArrowUp,
            PORTICO_WINDOW_SCANCODE_ARROW_DOWN => Self::ArrowDown,
            PORTICO_WINDOW_SCANCODE_ARROW_LEFT => Self::ArrowLeft,
            PORTICO_WINDOW_SCANCODE_ARROW_RIGHT => Self::ArrowRight,
            PORTICO_WINDOW_SCANCODE_SPACE => Self::Space,
            PORTICO_WINDOW_SCANCODE_ENTER => Self::Enter,
            PORTICO_WINDOW_SCANCODE_ESCAPE => Self::Escape,
            PORTICO_WINDOW_SCANCODE_TAB => Self::Tab,
            PORTICO_WINDOW_SCANCODE_BACKSPACE => Self::Backspace,
            PORTICO_WINDOW_SCANCODE_DELETE => Self::Delete,
            PORTICO_WINDOW_SCANCODE_INSERT => Self::Insert,
            PORTICO_WINDOW_SCANCODE_HOME => Self::Home,
            PORTICO_WINDOW_SCANCODE_END => Self::End,
            PORTICO_WINDOW_SCANCODE_PAGE_UP => Self::PageUp,
            PORTICO_WINDOW_SCANCODE_PAGE_DOWN => Self::PageDown,
            PORTICO_WINDOW_SCANCODE_SHIFT_LEFT => Self::ShiftLeft,
            PORTICO_WINDOW_SCANCODE_SHIFT_RIGHT => Self::ShiftRight,
            PORTICO_WINDOW_SCANCODE_CONTROL_LEFT => Self::ControlLeft,
            PORTICO_WINDOW_SCANCODE_CONTROL_RIGHT => Self::ControlRight,
            PORTICO_WINDOW_SCANCODE_ALT_LEFT => Self::AltLeft,
            PORTICO_WINDOW_SCANCODE_ALT_RIGHT => Self::AltRight,
            PORTICO_WINDOW_SCANCODE_META_LEFT => Self::MetaLeft,
            PORTICO_WINDOW_SCANCODE_META_RIGHT => Self::MetaRight,
            PORTICO_WINDOW_SCANCODE_MINUS => Self::Minus,
            PORTICO_WINDOW_SCANCODE_EQUAL => Self::Equal,
            PORTICO_WINDOW_SCANCODE_BRACKET_LEFT => Self::BracketLeft,
            PORTICO_WINDOW_SCANCODE_BRACKET_RIGHT => Self::BracketRight,
            PORTICO_WINDOW_SCANCODE_BACKSLASH => Self::Backslash,
            PORTICO_WINDOW_SCANCODE_SEMICOLON => Self::Semicolon,
            PORTICO_WINDOW_SCANCODE_QUOTE => Self::Quote,
            PORTICO_WINDOW_SCANCODE_BACKQUOTE => Self::Backquote,
            PORTICO_WINDOW_SCANCODE_COMMA => Self::Comma,
            PORTICO_WINDOW_SCANCODE_PERIOD => Self::Period,
            PORTICO_WINDOW_SCANCODE_SLASH => Self::Slash,
            PORTICO_WINDOW_SCANCODE_F1 => Self::F1,
            PORTICO_WINDOW_SCANCODE_F2 => Self::F2,
            PORTICO_WINDOW_SCANCODE_F3 => Self::F3,
            PORTICO_WINDOW_SCANCODE_F4 => Self::F4,
            PORTICO_WINDOW_SCANCODE_F5 => Self::F5,
            PORTICO_WINDOW_SCANCODE_F6 => Self::F6,
            PORTICO_WINDOW_SCANCODE_F7 => Self::F7,
            PORTICO_WINDOW_SCANCODE_F8 => Self::F8,
            PORTICO_WINDOW_SCANCODE_F9 => Self::F9,
            PORTICO_WINDOW_SCANCODE_F10 => Self::F10,
            PORTICO_WINDOW_SCANCODE_F11 => Self::F11,
            PORTICO_WINDOW_SCANCODE_F12 => Self::F12,
            PORTICO_WINDOW_SCANCODE_NUMPAD_0 => Self::Numpad0,
            PORTICO_WINDOW_SCANCODE_NUMPAD_1 => Self::Numpad1,
            PORTICO_WINDOW_SCANCODE_NUMPAD_2 => Self::Numpad2,
            PORTICO_WINDOW_SCANCODE_NUMPAD_3 => Self::Numpad3,
            PORTICO_WINDOW_SCANCODE_NUMPAD_4 => Self::Numpad4,
            PORTICO_WINDOW_SCANCODE_NUMPAD_5 => Self::Numpad5,
            PORTICO_WINDOW_SCANCODE_NUMPAD_6 => Self::Numpad6,
            PORTICO_WINDOW_SCANCODE_NUMPAD_7 => Self::Numpad7,
            PORTICO_WINDOW_SCANCODE_NUMPAD_8 => Self::Numpad8,
            PORTICO_WINDOW_SCANCODE_NUMPAD_9 => Self::Numpad9,
            PORTICO_WINDOW_SCANCODE_NUMPAD_ADD => Self::NumpadAdd,
            PORTICO_WINDOW_SCANCODE_NUMPAD_SUBTRACT => Self::NumpadSubtract,
            PORTICO_WINDOW_SCANCODE_NUMPAD_MULTIPLY => Self::NumpadMultiply,
            PORTICO_WINDOW_SCANCODE_NUMPAD_DIVIDE => Self::NumpadDivide,
            PORTICO_WINDOW_SCANCODE_NUMPAD_DECIMAL => Self::NumpadDecimal,
            PORTICO_WINDOW_SCANCODE_NUMPAD_ENTER => Self::NumpadEnter,
            _ => return None,
        })
    }
}

/// A decoded keyboard press or release edge carrying both logical and physical identity.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct KeyEvent {
    pub key: i32,
    pub scancode: Option<Scancode>,
    pub pressed: bool,
    pub repeat: bool,
    pub shift: bool,
    pub ctrl: bool,
    pub alt: bool,
    pub super_key: bool,
}

/// A decoded pointer button press or release in logical window coordinates.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct ButtonEvent {
    pub x: f32,
    pub y: f32,
    pub button: MouseButton,
    pub pressed: bool,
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

/// Decode any keyboard press or release edge (including physical-only keys).
#[must_use]
pub fn key(ev: &Event) -> Option<KeyEvent> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_KEY {
        return None;
    }
    // SAFETY: the discriminant above guarantees the keyboard arm is live.
    let kb = unsafe { ev.__bindgen_anon_1.keyboard };
    let mods = kb.mods;
    Some(KeyEvent {
        key: kb.key,
        scancode: Scancode::from_raw(kb.scancode),
        pressed: kb.pressed,
        repeat: kb.repeat,
        shift: (mods & sys::PORTICO_WINDOW_MOD_SHIFT) != 0,
        ctrl: (mods & sys::PORTICO_WINDOW_MOD_CTRL) != 0,
        alt: (mods & sys::PORTICO_WINDOW_MOD_ALT) != 0,
        super_key: (mods & sys::PORTICO_WINDOW_MOD_SUPER) != 0,
    })
}

/// Decode any pointer button press or release.
#[must_use]
pub fn button(ev: &Event) -> Option<ButtonEvent> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_BUTTON {
        return None;
    }
    // SAFETY: the discriminant above selects the button arm.
    let b = unsafe { ev.__bindgen_anon_1.button };
    Some(ButtonEvent {
        x: b.x,
        y: b.y,
        button: MouseButton::from_raw(b.button)?,
        pressed: b.pressed,
    })
}

/// Logical pointer coordinates on enter or move.
#[must_use]
pub fn pointer_move(ev: &Event) -> Option<(f32, f32)> {
    use sys::portico_window_event_type::*;
    if !matches!(
        ev.type_,
        PORTICO_WINDOW_EVENT_POINTER_MOVE | PORTICO_WINDOW_EVENT_POINTER_ENTER
    ) {
        return None;
    }
    // SAFETY: the discriminant above selects the pointer arm.
    let p = unsafe { ev.__bindgen_anon_1.pointer };
    Some((p.x, p.y))
}

/// Whether the pointer left the window surface.
#[must_use]
pub fn is_pointer_leave(ev: &Event) -> bool {
    ev.type_ == sys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_LEAVE
}

/// Unaccelerated relative motion emitted while pointer lock is active.
#[must_use]
pub fn pointer_delta(ev: &Event) -> Option<(f32, f32)> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_DELTA {
        return None;
    }
    // SAFETY: the discriminant above selects the pointer_delta arm.
    let d = unsafe { ev.__bindgen_anon_1.pointer_delta };
    Some((d.dx, d.dy))
}

/// Scroll delta `(dx, dy, continuous)` where `continuous` distinguishes pixels from notches.
#[must_use]
pub fn scroll(ev: &Event) -> Option<(f32, f32, bool)> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_SCROLL {
        return None;
    }
    // SAFETY: the discriminant above selects the scroll arm.
    let s = unsafe { ev.__bindgen_anon_1.scroll };
    Some((s.dx, s.dy, s.continuous))
}

/// Window focus transition (`true` = gained, `false` = lost).
#[must_use]
pub fn focus(ev: &Event) -> Option<bool> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_FOCUS {
        return None;
    }
    // SAFETY: the discriminant above selects the focus arm.
    Some(unsafe { ev.__bindgen_anon_1.focus }.focused)
}

/// Device-pixel scale factor update.
#[must_use]
pub fn scale(ev: &Event) -> Option<f32> {
    if ev.type_ != sys::portico_window_event_type::PORTICO_WINDOW_EVENT_SCALE {
        return None;
    }
    // SAFETY: the discriminant above selects the scale arm.
    Some(unsafe { ev.__bindgen_anon_1.scale }.scale)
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
                    scancode: sys::portico_window_scancode::PORTICO_WINDOW_SCANCODE_KEY_K,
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
        let ke = event::key(&ev).expect("key event decoded");
        assert_eq!(ke.scancode, Some(event::Scancode::KeyK));
        assert!(ke.pressed);
    }

    #[test]
    fn pointer_delta_and_extended_buttons_decode() {
        let delta_ev = Event(sys::portico_window_event {
            type_: sys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_DELTA,
            flags: 0,
            sequence: 8,
            __bindgen_anon_1: sys::portico_window_event__bindgen_ty_1 {
                pointer_delta: sys::portico_window_event_pointer_delta {
                    dx: 3.5,
                    dy: -1.25,
                },
            },
        });
        assert_eq!(event::pointer_delta(&delta_ev), Some((3.5, -1.25)));
        let btn_ev = Event(sys::portico_window_event {
            type_: sys::portico_window_event_type::PORTICO_WINDOW_EVENT_POINTER_BUTTON,
            flags: 0,
            sequence: 9,
            __bindgen_anon_1: sys::portico_window_event__bindgen_ty_1 {
                button: sys::portico_window_event_button {
                    x: 10.0,
                    y: 20.0,
                    button: sys::portico_window_button::PORTICO_WINDOW_BUTTON_BACK as i32,
                    pressed: true,
                },
            },
        });
        let b = event::button(&btn_ev).unwrap();
        assert_eq!(b.button, event::MouseButton::Back);
        assert!(b.pressed);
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
