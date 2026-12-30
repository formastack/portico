fn main() {
    let bindings = portico_build::bindings("gamepad")
        .allowlist_function("portico_gamepad_.*")
        .allowlist_type("portico_gamepad_.*")
        .allowlist_var("PORTICO_GAMEPAD_.*")
        .generate()
        .expect("bindgen failed to generate gamepad bindings");
    portico_build::write_bindings(bindings);
}
