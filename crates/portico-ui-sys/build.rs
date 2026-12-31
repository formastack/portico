//! Build script for `portico-ui-sys`.

#[path = "../graphics_build.rs"]
mod graphics_build;
use optics_build::{SysLibConfig, write_bindings};

fn main() {
    let probed = graphics_build::probe_and_link(&SysLibConfig {
        pkg_name: "portico-ui",
        env_prefix: "PORTICO_UI",
        dep_env_prefixes: &["OPTICS_TEXT", "OPTICS_GFX"],
        include_libs: &["ui"],
        extra_pkg_config_includes: &[],
    });

    let bindings = probed
        .bindgen_builder()
        .allowlist_function("portico_ui_.*")
        .allowlist_type("portico_ui")
        .allowlist_type("portico_ui_.*")
        .allowlist_var("PORTICO_UI_.*")
        // Header-only motion primitives (<portico/ui/motion.h>) live in pure Safe Rust
        // under `portico_ui::motion` (ADR-0177); exclude them from FFI bindings.
        .blocklist_type("portico_ui_spring")
        .blocklist_type("portico_ui_spring_params")
        .blocklist_type("portico_ui_hysteresis.*")
        .blocklist_function("portico_ui_spring_.*")
        .blocklist_function("portico_ui_hysteresis_.*")
        .blocklist_function("portico_ui_motion_.*")
        .blocklist_function("portico_ui_ease_.*")
        .blocklist_function("portico_ui_smoothstep")
        .blocklist_var("PORTICO_UI_MOTION_.*")
        // Opaque handle types and optics_gfx_result are blocklisted and
        // re-exported from optics-gfx-sys; POD value types embedded by-value in
        // ui structs are bound locally so bindgen can emit Copy/Clone/Debug
        // derives for those outer structs.
        .allowlist_type("optics_gfx_color")
        .allowlist_type("optics_gfx_point")
        .allowlist_type("optics_gfx_corner_radii")
        .allowlist_type("optics_gfx_rect")
        .blocklist_type("optics_gfx_canvas")
        .blocklist_type("optics_gfx_device")
        .blocklist_type("optics_gfx_image")
        .blocklist_type("optics_gfx_result")
        .blocklist_function("optics_gfx_.*")
        .blocklist_var("OPTICS_GFX_.*")
        .raw_line(
            "pub use optics_gfx_sys::{optics_gfx_canvas, optics_gfx_color_from_linear, \
             optics_gfx_color_rgba, optics_gfx_color_to_linear, optics_gfx_device, \
             optics_gfx_image, optics_gfx_result, optics_gfx_vec4};",
        )
        // portico_ui_icon_id and portico_ui_text_family are extensible at runtime
        // (portico_ui_icon_register / portico_ui_register_font_family hand out
        // handles beyond the built-in variants), so both must be transparent newtypes.
        .newtype_enum("portico_ui_icon_id")
        .newtype_enum("portico_ui_text_family")
        .layout_tests(true)
        .generate()
        .expect("bindgen failed to generate ui bindings");

    write_bindings(&bindings);
}
