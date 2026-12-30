//! NativeActivity library loaded via android.app.lib_name = portico_mobile.
#![cfg(target_os = "android")]

use portico_android::AppDirs;
use portico_android::app::{Application, Config, RunError};

portico_android::main!(run);

fn run(dirs: AppDirs) -> Result<(), RunError> {
    let data = dirs.data().display().to_string();
    let mut show_directory = false;
    Application::run(Config::new("Portico")?, |frame, _| {
        frame.column().show(|frame| {
            frame.label("Hello, Portico");
            frame.checkbox("Show application data directory", &mut show_directory);
            if show_directory {
                frame.label(&data);
            }
        });
    })
}
