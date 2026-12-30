fn main() {
    let bindings = portico_build::bindings("window")
        .allowlist_function("portico_window_.*")
        .allowlist_type("portico_window_.*")
        .allowlist_var("PORTICO_WINDOW_.*")
        .generate()
        .expect("bindgen failed to generate window bindings");
    portico_build::write_bindings(bindings);
}
