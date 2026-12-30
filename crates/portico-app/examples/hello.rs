//! A real window driven entirely from Rust via app.
//!
//! Requires the full Portico desktop stack and a graphical session.
//! On Linux, use a Wayland compositor and a Vulkan-capable GPU.
//! The closure keeps the application state across frames.

use portico_app::{Application, Config, window};

fn main() -> Result<(), portico_app::RunError> {
    let mut wrap = true;
    let mut zoom = 1.5f32;

    println!(
        "portico-window {} (backend: {}). System colour scheme: {:?}",
        window::version(),
        window::backend_name(),
        window::query_system_color_scheme()
    );

    let cfg = Config::new("portico-app — hello")?.size(720, 480);
    Application::run(cfg, |f, _| {
        f.column().show(|f| {
            f.label("Hello, Portico");
            f.label("Cross-platform application shell over gfx / text / window / ui");
            f.separator();
            f.checkbox("Wrap", &mut wrap);
            f.slider("Zoom", &mut zoom, 0.5, 4.0);

            if f.button("Pick a file") {
                match window::pick_file(Some("Pick")) {
                    Some(uri) => println!("picked: {uri}"),
                    None => println!("cancelled"),
                }
            }
        });
    })
}
