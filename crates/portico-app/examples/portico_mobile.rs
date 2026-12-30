//! NativeActivity library loaded via android.app.lib_name = portico_mobile.
#![cfg(target_os = "android")]

use portico_android::{Activity, AppDirs};
use portico_app::{Application, Config, RunError};

portico_android::main!(run, with_activity);

fn run(dirs: AppDirs, activity: &Activity) -> Result<(), RunError> {
    let data = dirs.data().display().to_string();
    // Version 1 contains one checkbox. Unknown snapshots use the default.
    let mut show_directory = activity.saved_state() == [1, 1];
    Application::run(Config::new("Portico")?, |frame, _| {
        frame.column().show(|frame| {
            frame.label("Hello, Portico");
            if frame.checkbox("Show application data directory", &mut show_directory) {
                activity
                    .set_saved_state(&[1, u8::from(show_directory)])
                    .expect("two-byte Activity snapshot");
            }
            if show_directory {
                frame.label(&data);
            }
        });
    })
}
