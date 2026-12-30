//! Relay rpaths from `portico-window-sys` and republish for downstream crates.

fn main() {
    println!("cargo::metadata=frame_hints=1");
    optics_build::relay_rpaths(&["DEP_PORTICO_WINDOW_RPATHS"], true);
}
