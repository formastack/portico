#[path = "../graphics_build.rs"]
mod graphics_build;
use optics_build::{SysLibConfig, write_bindings};

fn main() {
    let probed = graphics_build::probe_and_link(&SysLibConfig {
        pkg_name: "portico-render",
        env_prefix: "PORTICO_RENDER",
        dep_env_prefixes: &["PORTICO_WINDOW", "OPTICS_GFX"],
        include_libs: &["render", "window"],
        extra_pkg_config_includes: &[],
    });
    let bindings = probed
        .bindgen_builder()
        .allowlist_function("portico_render_.*")
        .allowlist_type("portico_render_.*")
        .allowlist_var("PORTICO_RENDER_.*")
        .blocklist_type("optics_gfx_.*")
        .blocklist_type("portico_window_.*")
        .raw_line("pub use optics_gfx_sys::{optics_gfx_canvas, optics_gfx_device, optics_gfx_encoder, optics_gfx_frame, optics_gfx_rect, optics_gfx_result};")
        .raw_line("pub use portico_window_sys::{portico_window_a11y_visit_fn, portico_window_event, portico_window_event_fn, portico_window_node_id, portico_window_ui_host, portico_window_ui_services};")
        .generate()
        .expect("bindgen failed to generate render bindings");
    write_bindings(&bindings);
}
