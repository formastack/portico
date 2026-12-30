//! Exercise the public Rust callbacks through the native event loop.
use portico_window::{Input, sys};

#[test]
fn folded_input_preserves_key_levels_when_edge_history_overflows() {
    let mut raw = sys::portico_window_input {
        key_count: u32::MAX,
        ..Default::default()
    };
    let key = sys::PORTICO_WINDOW_KEY_F12 as usize;
    raw.key_state.down[key / 32] = 1 << (key % 32);
    raw.key_state.overflowed = true;
    for (dst, byte) in raw.text_utf8.iter_mut().zip("界".bytes()) {
        *dst = byte as _;
    }
    let input = Input(&raw);
    assert!(input.key_down(key as i32));
    assert!(!input.key_down(key as i32 + 1));
    assert_eq!(input.keys().len(), raw.keys.len());
    assert_eq!(input.text(), "界");
}

#[cfg(any(target_os = "linux", target_os = "windows"))]
mod desktop {
    use super::*;
    use portico_window::{
        Config, Handler, Handles, Lifecycle, RunError, Surface, Window, window_close,
    };

    #[derive(Clone, Copy)]
    enum Exit {
        RejectAttach,
        RejectFrame,
        Close,
    }

    struct Probe {
        exit: Exit,
        handles: Option<Handles>,
        calls: Vec<&'static str>,
    }

    impl Handler for Probe {
        fn attach(&mut self, surface: Surface<'_>) -> bool {
            self.calls.push("attach");
            let handles = surface.handles();
            #[cfg(target_os = "linux")]
            assert!(matches!(handles, Handles::Wayland { display, surface }
                if !display.is_null() && !surface.is_null()));
            #[cfg(target_os = "windows")]
            assert!(matches!(handles, Handles::Win32 { instance, hwnd }
                if !instance.is_null() && !hwnd.is_null()));
            self.handles = Some(handles);
            !matches!(self.exit, Exit::RejectAttach)
        }

        fn lifecycle(&mut self, event: Lifecycle) {
            self.calls.push(match event {
                Lifecycle::Resumed => "resume",
                Lifecycle::Paused => "pause",
            });
        }

        fn frame(&mut self, surface: Surface<'_>, input: Input<'_>) -> bool {
            self.calls.push("frame");
            assert_eq!(Some(surface.handles()), self.handles);
            let (w, h) = surface.pixel_size();
            assert!(w > 0 && h > 0 && surface.scale() > 0.0);
            assert!(input.0.display_size.x > 0.0 && input.0.display_size.y > 0.0);
            if matches!(self.exit, Exit::RejectFrame) {
                return false;
            }
            // No renderer is needed when closing before the first commit.
            window_close();
            true
        }

        fn detach(&mut self) {
            self.calls.push("detach");
            self.handles = None;
        }
    }

    #[test]
    #[ignore = "requires a Wayland compositor or interactive Windows desktop"]
    fn native_loop_pairs_attach_and_detach_on_success_and_failure() {
        // Sequential runs also verify that an error releases the native loop.
        for exit in [Exit::RejectAttach, Exit::RejectFrame, Exit::Close] {
            let mut probe = Probe {
                exit,
                handles: None,
                calls: Vec::new(),
            };
            let config = Config {
                width: 160,
                height: 120,
                ..Config::new("Portico handler conformance")
            };
            let result = Window::run(config, &mut probe);
            if matches!(exit, Exit::Close) {
                assert_eq!(result, Ok(()));
            } else {
                assert!(matches!(result, Err(RunError::Native(_))));
            }
            if matches!(exit, Exit::RejectAttach) {
                assert_eq!(probe.calls, ["attach"]);
            } else {
                assert_eq!(
                    probe.calls,
                    ["attach", "resume", "frame", "pause", "detach"]
                );
            }
        }
    }
}
