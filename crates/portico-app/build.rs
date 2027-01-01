//! Relay rpaths from `portico-app-sys` and republish for downstream crates.

fn main() {
    // Consumers can opt into the additive window API while supporting earlier SDKs.
    println!("cargo::metadata=caption_regions=1");
    optics_build::relay_rpaths(
        &[
            "DEP_PORTICO_APP_RPATHS",
            "DEP_PORTICO_RENDER_RPATHS",
            "DEP_PORTICO_WINDOW_RS_RPATHS",
            "DEP_PORTICO_UI_RS_RPATHS",
            "DEP_OPTICS_GFX_RS_RPATHS",
        ],
        true,
    );
}
