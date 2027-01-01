//! Relay rpaths from `portico-render-sys` and republish for downstream crates.

fn main() {
    optics_build::relay_rpaths(
        &[
            "DEP_PORTICO_RENDER_RPATHS",
            "DEP_PORTICO_WINDOW_RS_RPATHS",
            "DEP_OPTICS_GFX_RS_RPATHS",
        ],
        true,
    );
}
