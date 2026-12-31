//! Build script for `portico-app-sys`.

#[path = "../graphics_build.rs"]
mod graphics_build;
use optics_build::{SysLibConfig, write_bindings};

fn main() {
    let probed = graphics_build::probe_and_link(&SysLibConfig {
        pkg_name: "portico-app",
        env_prefix: "PORTICO_APP",
        dep_env_prefixes: &[
            "PORTICO_RENDER",
            "PORTICO_WINDOW",
            "PORTICO_UI",
            "OPTICS_TEXT",
            "OPTICS_GFX",
        ],
        include_libs: &["app", "render", "window", "ui"],
        extra_pkg_config_includes: &[],
    });

    let bindings = probed
        .bindgen_builder()
        .allowlist_function("portico_app_.*")
        .allowlist_type("portico_app_.*")
        .allowlist_var("PORTICO_APP_VERSION_.*")
        .blocklist_type("optics_gfx_.*")
        .blocklist_function("optics_gfx_.*")
        .blocklist_var("OPTICS_GFX_.*")
        .blocklist_type("portico_window_.*")
        .blocklist_function("portico_window_.*")
        .blocklist_var("PORTICO_WINDOW_.*")
        .blocklist_type("portico_render_.*")
        .blocklist_type("portico_ui")
        .blocklist_type("portico_ui_.*")
        .blocklist_function("portico_ui_.*")
        .blocklist_var("PORTICO_UI_.*")
        .raw_line("pub use optics_gfx_sys::{optics_gfx_device, optics_gfx_encoder, optics_gfx_result};")
        .raw_line("pub use portico_window_sys::portico_window_event_fn;")
        .raw_line("pub use portico_render_sys::{portico_render_headless, portico_render_prepare_fn, portico_render_record_fn};")
        .raw_line(
            "pub use portico_ui_sys::{portico_ui, portico_ui_announcement_priority, portico_ui_feedback_event, portico_ui_input, portico_ui_key_convention};",
        )
        .layout_tests(true)
        .generate()
        .expect("bindgen failed to generate app bindings");

    write_bindings(&bindings);
}
