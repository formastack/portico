fn main() {
    let bindings = portico_build::bindings("audio")
        .allowlist_function("portico_audio_.*")
        .allowlist_type("portico_audio_.*")
        .allowlist_var("PORTICO_AUDIO_.*")
        .generate()
        .expect("bindgen failed for portico-audio");
    portico_build::write_bindings(bindings);
}
