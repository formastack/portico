//! Build support for the renderer-independent Portico platform libraries.
//!
//! A build script selects exactly one package from a Meson build, an SDK
//! prefix, system pkg-config, or a native build private to its OUT_DIR.
//! Cross builds must supply the target package explicitly.
#![forbid(unsafe_code)]

use std::env;
use std::path::{Path, PathBuf};
use std::process::Command;

fn path(key: &str) -> Option<PathBuf> {
    println!("cargo:rerun-if-env-changed={key}");
    env::var_os(key)
        .filter(|s| !s.is_empty())
        .map(PathBuf::from)
}

fn flag(key: &str) -> bool {
    path(key)
        .is_some_and(|s| s != Path::new("0") && !s.to_string_lossy().eq_ignore_ascii_case("false"))
}

fn watch(path: &Path) {
    println!("cargo:rerun-if-changed={}", path.display());
}

fn local_build(root: &Path, component: &str) -> PathBuf {
    assert_eq!(
        env::var_os("HOST"),
        env::var_os("TARGET"),
        "cross compiling requires a target PORTICO_BUILD_DIR or PORTICO_PREBUILT_DIR"
    );
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("native");
    for file in [
        "meson.build",
        "meson_options.txt",
        "libs/meson.build",
        "libs/version.h",
    ] {
        watch(&root.join(file));
    }
    watch(&root.join("libs").join(component));
    if !out.join("build.ninja").exists() {
        let mut setup = Command::new("meson");
        setup.arg("setup").arg(&out).arg(root).args([
            "--buildtype=release",
            "-Ddefault_library=both",
            "-Drender=disabled",
            "-Dui=false",
        ]);
        for feature in ["audio", "gamepad"] {
            let value = if feature == component {
                "enabled"
            } else {
                "disabled"
            };
            setup.arg(format!("-D{feature}={value}"));
        }
        assert!(
            setup.status().expect("run meson setup").success(),
            "Meson configuration failed"
        );
    }
    let jobs = env::var("NUM_JOBS").unwrap_or_else(|_| "1".into());
    assert!(
        Command::new("meson")
            .args(["compile", "-j", &jobs, "-C"])
            .arg(&out)
            .status()
            .expect("run meson compile")
            .success(),
        "Meson build failed"
    );
    out
}

fn sdk_metadata(root: &Path, file: &str) -> PathBuf {
    for subdir in ["lib/pkgconfig", "lib64/pkgconfig", "share/pkgconfig"] {
        let dir = root.join(subdir);
        if dir.join(file).is_file() {
            return dir;
        }
    }
    if let Ok(entries) = root.join("lib").read_dir() {
        let mut matches = entries
            .flatten()
            .map(|e| e.path().join("pkgconfig"))
            .filter(|dir| dir.join(file).is_file());
        if let Some(dir) = matches.next() {
            assert!(
                matches.next().is_none(),
                "ambiguous multiarch SDK for {file}"
            );
            return dir;
        }
    }
    panic!("{} is missing {file}", root.display());
}

fn pkg_file(component: &str, package: &str, version: &str) -> Option<PathBuf> {
    let prefix = package.to_ascii_uppercase().replace('-', "_");
    let build = path(&format!("{prefix}_BUILD_DIR")).or_else(|| path("PORTICO_BUILD_DIR"));
    let source = path(&format!("{prefix}_SOURCE_DIR")).or_else(|| path("PORTICO_SOURCE_DIR"));
    let prebuilt = path("PORTICO_PREBUILT_DIR");
    let installed = flag(&format!("{prefix}_USE_INSTALLED")) || flag("PORTICO_USE_INSTALLED");
    let no_auto = flag("PORTICO_NO_AUTO_BUILD") || flag("OPTICS_NO_AUTO_BUILD");
    if let Some(root) = prebuilt {
        let file = format!("{package}.pc");
        return Some(sdk_metadata(&root, &file).join(file));
    }
    if installed {
        return None;
    }
    let source = source.unwrap_or_else(|| PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../.."));
    let local = source.join("build");
    let file = format!("{package}-uninstalled.pc");
    let build = if let Some(dir) = build {
        dir
    } else if local.join("meson-uninstalled").join(&file).is_file() {
        local
    } else if no_auto
        || pkg_config::Config::new()
            .cargo_metadata(false)
            .exactly_version(version)
            .probe(package)
            .is_ok()
    {
        return None;
    } else {
        local_build(&source, component)
    };
    let dir = build.join("meson-uninstalled");
    assert!(
        dir.join(&file).is_file(),
        "{} is missing {file}",
        dir.display()
    );
    Some(dir.join(file))
}

fn rpaths(paths: &str) {
    let os = env::var("CARGO_CFG_TARGET_OS");
    // Android packages carry their own libraries. Keep build-host paths
    // out of the ELF and out of transitive DEP_*_RPATHS metadata.
    let paths = if os.as_deref() == Ok("android") {
        ""
    } else {
        paths
    };
    println!("cargo:rpaths={paths}");
    if paths.is_empty() || os.as_deref() == Ok("windows") {
        return;
    }
    if os.as_deref() != Ok("macos") {
        println!("cargo:rustc-link-arg=-Wl,--disable-new-dtags");
    }
    for dir in paths.split(';') {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
    }
}

/// Relay runtime paths from a native dependency to a Rust wrapper and its tests.
pub fn relay(component: &str) {
    println!("cargo:rerun-if-changed=build.rs");
    rpaths(&env::var(format!("DEP_PORTICO_{component}_RPATHS")).unwrap_or_default());
}

fn stage_windows_dll(lib: &Path, stem: &str, version: &str) {
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let profile = out
        .ancestors()
        .find(|p| p.file_name().is_some_and(|name| name == "build"))
        .and_then(Path::parent)
        .expect("Cargo profile directory");
    let names = [
        format!("lib{stem}-{version}.dll"),
        format!("{stem}-{version}.dll"),
        format!("{stem}.dll"),
        format!("lib{stem}.dll"),
    ];
    let dll = [lib.to_owned(), lib.join("../bin")]
        .into_iter()
        .flat_map(|dir| names.iter().map(move |name| dir.join(name)))
        .find(|dll| dll.is_file())
        .expect("missing runtime DLL next to import library or in SDK bin/");
    watch(&dll);
    for dir in [
        profile.to_owned(),
        profile.join("deps"),
        profile.join("examples"),
    ] {
        std::fs::create_dir_all(&dir).expect("create Cargo DLL directory");
        let dest = dir.join(dll.file_name().unwrap());
        std::fs::copy(&dll, &dest).unwrap_or_else(|err| panic!("stage {}: {err}", dest.display()));
    }
}

fn static_library(stem: &str, os: &str) -> String {
    // On Windows the ordinary <stem>.lib names the DLL import library.
    // Meson always names the static archive lib<stem>.a.
    if os == "windows" {
        format!("static:-bundle,+verbatim=lib{stem}.a")
    } else {
        format!("static:-bundle={stem}")
    }
}

/// Link one Portico component and configure its C23 FFI generator.
pub fn bindings(component: &str) -> bindgen::Builder {
    let package = format!("portico-{component}");
    let stem = format!("portico_{component}");
    let version = env::var("CARGO_PKG_VERSION").unwrap();
    let file = pkg_file(component, &package, &version);
    let query = if let Some(file) = file.as_ref() {
        watch(file);
        println!("cargo:pkg_dir={}", file.parent().unwrap().display());
        // An explicit .pc path selects only this component and leaves the
        // process environment and the other projects' search paths alone.
        file.to_str()
            .expect("pkg-config requires UTF-8 package paths")
    } else {
        package.as_str()
    };
    // Paired graphics clients may request one linkage for the full stack.
    let statik = ["PORTICO_STATIC", "OPTICS_STATIC", "PKG_CONFIG_ALL_STATIC"]
        .into_iter()
        .any(flag);
    let dynamic = [
        "PORTICO_DYNAMIC",
        "OPTICS_DYNAMIC",
        "PKG_CONFIG_ALL_DYNAMIC",
    ]
    .into_iter()
    .any(flag);
    assert!(
        !(statik && dynamic),
        "conflicting static and dynamic link modes"
    );
    let probe = |mode| {
        pkg_config::Config::new()
            .cargo_metadata(false)
            .statik(mode)
            .exactly_version(&version)
            .probe(query)
            .unwrap_or_else(|err| panic!("cannot resolve {package} {version}: {err}"))
    };
    let lib = probe(false);
    let target = env::var("CARGO_CFG_TARGET_OS").unwrap();
    let shared_name = match target.as_str() {
        "macos" => format!("lib{stem}.dylib"),
        "windows" => format!("lib{stem}.dll.a"),
        _ => format!("lib{stem}.so"),
    };
    let artifact = |name: &str| {
        lib.link_paths
            .iter()
            .map(|dir| dir.join(name))
            .find(|f| f.is_file())
    };
    let archive = artifact(&format!("lib{stem}.a"));
    let shared = artifact(&shared_name).or_else(|| {
        if target == "windows" {
            artifact(&format!("{stem}.lib"))
        } else {
            None
        }
    });
    let static_link = statik
        || (!dynamic
            && (env::var_os("CARGO_FEATURE_STATIC").is_some()
                || (shared.is_none() && archive.is_some())));
    let selected = if static_link { archive } else { shared };
    if let Some(artifact) = &selected {
        watch(artifact);
        if target == "windows" && !static_link {
            stage_windows_dll(artifact.parent().unwrap(), &stem, &version);
        }
    } else if static_link || !lib.link_paths.is_empty() {
        panic!(
            "missing {} library for {package} in {:?}",
            if static_link { "static" } else { "shared" },
            lib.link_paths
        );
    }
    let lib = if static_link { probe(true) } else { lib };
    let linkage = if static_link { "static" } else { "dynamic" };
    println!("cargo:link_mode={linkage}");
    for dir in &lib.link_paths {
        println!("cargo:rustc-link-search=native={}", dir.display());
    }
    // An exact-version query can repeat the selected package. Rust rejects
    // repeated native link modifiers. Preserve the last archive and leave
    // the order of its private system dependencies intact.
    for (i, name) in lib.libs.iter().enumerate() {
        if name == &stem && lib.libs[i + 1..].contains(name) {
            continue;
        }
        let directive = if name == &stem && static_link {
            static_library(name, &target)
        } else {
            name.clone()
        };
        println!("cargo:rustc-link-lib={directive}");
    }
    // Meson emits absolute paths for NDK stubs (e.g. libaaudio.so).
    // A cdylib may otherwise link with unresolved imports and fail at load.
    for (i, file) in lib.link_files.iter().enumerate() {
        if lib.link_files[i + 1..].contains(file) {
            continue;
        }
        let name = file
            .file_name()
            .and_then(|s| s.to_str())
            .expect("native library filename");
        println!(
            "cargo:rustc-link-search=native={}",
            file.parent().unwrap().display()
        );
        let kind = if name.ends_with(".a") && !name.ends_with(".dll.a") {
            "static:-bundle,+verbatim"
        } else {
            "dylib:+verbatim"
        };
        println!("cargo:rustc-link-lib={kind}={name}");
    }
    for dir in &lib.framework_paths {
        println!("cargo:rustc-link-search=framework={}", dir.display());
    }
    for name in &lib.frameworks {
        println!("cargo:rustc-link-lib=framework={name}");
    }
    let paths = if static_link {
        String::new()
    } else {
        lib.link_paths
            .iter()
            .map(|dir| dir.display().to_string())
            .collect::<Vec<_>>()
            .join(";")
    };
    rpaths(&paths);
    let mut builder = bindgen::Builder::default()
        .rust_edition(bindgen::RustEdition::Edition2024)
        .header("wrapper.h")
        .clang_arg("-std=c23")
        .default_enum_style(bindgen::EnumVariation::Rust {
            non_exhaustive: false,
        })
        .derive_default(true)
        .derive_debug(true)
        .parse_callbacks(Box::new(bindgen::CargoCallbacks::new()));
    if static_link {
        builder = builder.clang_arg(format!("-D{}_STATIC=1", stem.to_ascii_uppercase()));
    }
    for dir in &lib.include_paths {
        builder = builder.clang_arg(format!("-I{}", dir.display()));
    }
    for (name, value) in &lib.defines {
        builder = builder.clang_arg(format!("-D{name}={}", value.as_deref().unwrap_or("1")));
    }
    builder
}

/// Emit the generated Rust bindings where the FFI crate includes them.
pub fn write_bindings(bindings: bindgen::Bindings) {
    bindings
        .write_to_file(PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("bindings.rs"))
        .expect("write bindings.rs");
}

#[cfg(test)]
mod tests {
    #[test]
    fn windows_archives_cannot_resolve_to_the_dll_import_library() {
        assert_eq!(
            super::static_library("portico_window", "windows"),
            "static:-bundle,+verbatim=libportico_window.a"
        );
        assert_eq!(
            super::static_library("portico_audio", "linux"),
            "static:-bundle=portico_audio"
        );
    }
}
