//! Native services without Optics. Enable the gamepad feature.
#![cfg(target_os = "android")]

use portico_android::{Activity, AppDirs, window};
use portico_audio::OutputStream;
use portico_gamepad::Button;
use window::{Config, Handler, Input, Lifecycle, RunError, Surface, Window};

portico_android::main!(run, with_activity);

struct Probe<'a> {
    activity: &'a Activity,
    audio: Option<OutputStream>,
}

impl Handler for Probe<'_> {
    fn lifecycle(&mut self, event: Lifecycle) {
        let _ = self
            .activity
            .set_gamepads_enabled(event == Lifecycle::Resumed);
        self.audio = match event {
            Lifecycle::Resumed => OutputStream::open(48_000, 1, 4096).ok(),
            Lifecycle::Paused => None,
        };
    }

    fn frame(&mut self, _: Surface<'_>, _: Input<'_>) -> bool {
        let start = self
            .activity
            .poll_gamepads(|pads| pads.iter().any(|pad| pad.pressed(Button::Start)));
        if start == Some(true) {
            window::window_close();
        }
        true
    }
}

fn run(_: AppDirs, activity: &Activity) -> Result<(), RunError> {
    let mut probe = Probe {
        activity,
        audio: None,
    };
    Window::run(Config::new("Portico"), &mut probe)
}
