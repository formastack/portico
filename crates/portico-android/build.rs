use std::env;
use std::path::PathBuf;

fn main() {
    println!("cargo::rerun-if-changed=src/host.c");
    println!("cargo::rerun-if-changed=src/dirs.h");
    println!("cargo::rerun-if-changed=../../libs/android_jni.h");
    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("android") {
        return;
    }
    println!("cargo::rerun-if-env-changed=ANDROID_NDK_HOME");
    println!("cargo::rerun-if-env-changed=NDK_HOME");
    let glue = ["NDK_HOME", "ANDROID_NDK_HOME"]
        .into_iter()
        .filter_map(env::var_os)
        .find(|path| !path.is_empty())
        .map(PathBuf::from)
        .expect("set NDK_HOME to the NDK used to build Portico")
        .join("sources/android/native_app_glue");
    println!("cargo::rerun-if-changed={}", glue.display());

    // Rust must provide the public entry in the final cdylib's export list.
    cc::Build::new()
        .file(glue.join("android_native_app_glue.c"))
        .define("ANativeActivity_onCreate", "portico_android_create")
        .warnings(false)
        .compile("portico_android_glue");
    cc::Build::new()
        .std("c23")
        .include(glue)
        .file("src/host.c")
        .compile("portico_android_host");
    println!("cargo::rustc-link-lib=android");
    println!("cargo::rustc-link-lib=log");
}
