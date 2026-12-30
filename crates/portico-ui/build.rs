//! Relay rpaths for `portico-ui` and republish for downstream crates.

fn main() {
    optics_build::relay_rpaths(&["DEP_PORTICO_UI_RPATHS", "DEP_OPTICS_GFX_RS_RPATHS"], true);
}
