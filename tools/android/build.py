#!/usr/bin/env python3
"""Build a signed Android debug APK or an unsigned release APK for external signing."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from aar import compile_host, platform_jar, sdk_argument
from cross import machine_file
from verify import CHECKS, C_EXAMPLE, DEMO, LAYER, NATIVE_ACTIVITY, require, verify_apk

ROOT = Path(__file__).resolve().parents[2]
OPTICS = Path(os.environ.get("PORTICO_OPTICS_SOURCE", ROOT.parent / "optics")).resolve()
ANDROID = "{http://schemas.android.com/apk/res/android}"
TARGET = "aarch64-linux-android"


def rust_toolchain(build, optics_build=None, *, optics_source=None):
    """Configure Cargo and bindgen against the selected native Android SDK."""
    compiler = build / "meson-info/intro-compilers.json"
    if not compiler.is_file():
        raise SystemExit(f"Build the Android libraries in {build} first")
    tools = Path(json.loads(compiler.read_bytes())["host"]["c"]["exelist"][0]).parent
    clang = tools / (TARGET + "33-clang")
    # Component overrides and prebuilt prefixes take precedence over the
    # selected build directory in the Rust FFI generators.
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("OPTICS_", "PORTICO_", "PKG_CONFIG", "TARGET_PKG_CONFIG"))
           and key not in ("CPATH", "C_INCLUDE_PATH", "LIBRARY_PATH")}
    metadata = [str(build / "meson-uninstalled")]
    if optics_build is not None:
        expected = optics_source or ROOT.parent / "optics"
        require(OPTICS == expected.resolve(),
                f"expected sibling Optics or the Cargo-selected checkout at {expected}")
        env["OPTICS_BUILD_DIR"] = str(optics_build)
        metadata.append(str(optics_build / "meson-uninstalled"))
    ndk = str(tools.parents[4])
    return tools, dict(env,
                       NDK_HOME=ndk, ANDROID_NDK_HOME=ndk,
                       CC_aarch64_linux_android=str(clang),
                       AR_aarch64_linux_android=str(tools / "llvm-ar"),
                       CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER=str(clang),
                       BINDGEN_EXTRA_CLANG_ARGS_aarch64_linux_android=(
                           f'--target={TARGET}33 --sysroot="{tools.parent / "sysroot"}"'),
                       PORTICO_BUILD_DIR=str(build), PKG_CONFIG_ALLOW_CROSS="1",
                       PKG_CONFIG_LIBDIR=os.pathsep.join(metadata))


def run(*args):
    subprocess.run(args, check=True, cwd=ROOT, timeout=900)


def cross_file(out, sdk, platform_only):
    out.mkdir(parents=True, exist_ok=True)
    if platform_only:
        cross = out / "platform.ini"
        machine = machine_file(sdk).encode()
    else:
        cross = out / "android.ini"
        machine = subprocess.check_output([sys.executable, OPTICS / "tools/android/cross.py", "--sdk", sdk],
                                          timeout=60)
    if cross.exists() and cross.read_bytes() != machine:
        sys.exit("cross toolchain changed, choose a fresh output directory")
    if not cross.exists():
        cross.write_bytes(machine)
    return cross


def configure(source, build, cross, *options):
    setup = ["--reconfigure"] if (build / "build.ninja").exists() else []
    run("meson", "setup", *setup, build, source, "--cross-file", cross, *options)


def build_projects(out, sdk, name, *, release, tests=False, platform_only=False, examples=False):
    """Build native services directly, adding the graphics stack only when requested."""
    cross = cross_file(out, sdk, platform_only)
    optics = out / ("optics-" + name)
    build = out / name
    ui = "false" if name == "canvas" else "true"
    options = ["--buildtype=release" if release else "--buildtype=debugoptimized",
               "-Db_ndebug=if-release",
               "-Dprefer_static=" + ("false" if tests else "true"),
               "-Ddefault_library=" + ("shared" if tests else "static"),
               "-Dtests=" + ("true" if tests else "false")]
    if platform_only:
        graphics = ["-Drender=disabled", "-Dui=false"]
    else:
        configure(OPTICS, optics, cross, *options, "-Dtext=" + ui)
        run("meson", "compile", "-C", optics)
        graphics = ["-Drender=enabled", "-Dui=" + ui,
                    "-Dpkg_config_path=" + str(optics / "meson-uninstalled")]
    demo = examples and not (tests or platform_only)
    configure(ROOT, build, cross, *options, *graphics, "-Daudio=enabled", "-Dgamepad=enabled",
              "-Dexamples=" + ("true" if demo else "false"), "-Ddevtools=disabled")
    run("meson", "compile", "-C", build, *(["portico_demo"] if demo else []))
    return build


def build_native(out, sdk, canvas, release):
    build = build_projects(out, sdk, "canvas" if canvas else "ui", release=release, examples=True)
    compilers = json.loads((build / "meson-info/intro-compilers.json").read_text())
    return build, Path(compilers["host"]["c"]["exelist"][0]).parent


def write_manifest(path, canvas, checks, example=C_EXAMPLE):
    ET.register_namespace("android", ANDROID[1:-1])
    manifest = ET.parse(ROOT / "examples/android/AndroidManifest.xml")
    if example != C_EXAMPLE:
        manifest.getroot().set("package", example.package)
        manifest.find("application/activity/meta-data").set(ANDROID + "value", example.module)
        if not example.vulkan:
            feature = manifest.find(f"uses-feature[@{ANDROID}name='android.hardware.vulkan.version']")
            manifest.getroot().remove(feature)
    if canvas:
        manifest.find("application").set(ANDROID + "hasCode", "false")
        manifest.find("application/activity").set(ANDROID + "name", NATIVE_ACTIVITY)
    elif checks:
        ET.SubElement(manifest.getroot(), "instrumentation",
                      {ANDROID + "name": CHECKS, ANDROID + "targetPackage": example.package})
    manifest.write(path, encoding="utf-8", xml_declaration=True)


def build_dex(stage, tools, jar, release, tests, aar=None):
    if aar:
        with zipfile.ZipFile(aar) as host:
            compiled = [host.extract("classes.jar", stage)]
    else:
        compiled = compile_host(stage / "classes", jar, tests)
    run(tools / "d8", "--lib", jar, "--min-api", "33", "--release" if release else "--debug",
        "--output", stage, *compiled)
    if list(stage.glob("*.dex")) != [stage / "classes.dex"]:
        sys.exit("expected one classes.dex")


def sign_debug(tools, key, aligned, apk):
    # Dedicated disposable debug key shared by both variants for adb install -r.
    if not key.exists():
        run("keytool", "-genkeypair", "-keystore", key, "-alias", "portico-debug",
            "-storepass", "android", "-keypass", "android", "-keyalg", "RSA", "-keysize", "2048",
            "-dname", "CN=Portico Debug", "-validity", "3650")
        key.chmod(0o600)
    signer = tools / "apksigner"
    run(signer, "sign", "--ks", key, "--ks-pass", "pass:android", "--v1-signing-enabled", "false",
        "--out", apk, aligned)


def package_apk(target, library, tools, ndk_bin, jar, *, app=C_EXAMPLE, aar=None, key=None,
                manifest=None, res=None, assets=(), version_name=None, canvas=False, tests=(), layer=None):
    """Assemble and inspect a single-library NativeActivity APK. Only debug builds take a key."""
    release = key is None
    checks = bool(tests)
    # Build from a clean class path, even when switching app/test sources.
    # Publish only the APK that passed verification. Meson keeps the unstripped library.
    with tempfile.TemporaryDirectory(dir=target.parent) as directory:
        stage = Path(directory)
        run(ndk_bin / "llvm-strip", "--strip-unneeded", "-o", stage / app.library, library)
        if manifest is None:
            manifest = stage / "AndroidManifest.xml"
            write_manifest(manifest, canvas, checks, app)
        if not canvas:
            build_dex(stage, tools, jar, release, tests, aar)
        unsigned = stage / "unsigned.apk"
        aligned = stage / "aligned.apk"
        debug = [] if release else ["--debug-mode"]
        link = [tools / "aapt2", "link", "-I", jar, "--manifest", manifest, *debug, "-o", unsigned]
        if version_name:
            link.extend(["--version-name", version_name])
        if res:
            run(tools / "aapt2", "compile", "--dir", res, "-o", stage / "resources.zip")
            link.append(stage / "resources.zip")
        run(*link)
        payload = []
        with zipfile.ZipFile(unsigned, "a") as package:
            if res:
                payload.extend(name for name in package.namelist() if name.startswith("res/"))
            for asset in assets:
                payload.append("assets/" + asset.name)
                package.write(asset, payload[-1])
            package.write(stage / app.library, "lib/arm64-v8a/" + app.library)
            if not canvas:
                package.write(stage / "classes.dex", "classes.dex")
            if layer:
                package.write(layer, "lib/arm64-v8a/" + LAYER)
        run(tools / "zipalign", "-P", "16", "4", unsigned, aligned)
        if release:
            apk = aligned
        else:
            apk = stage / "signed.apk"
            sign_debug(tools, key, aligned, apk)
        verify_apk(apk, tools, ndk_bin, canvas=canvas, release=release,
                   layer=bool(layer), checks=checks, app=app, payload=payload)
        apk.replace(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="build root (release builds use its release/ subtree)")
    parser.add_argument("--canvas", action="store_true", help="omit Java, text, UI and app")
    profile = parser.add_mutually_exclusive_group()
    profile.add_argument("--release", action="store_true", help="build an unsigned release APK")
    profile.add_argument("--validation-layer", type=Path, help=f"debug-only arm64-v8a {LAYER}")
    sdk_argument(parser)
    parser.add_argument("--build-tools", default="36.0.0")
    args = parser.parse_args()
    jar = platform_jar(parser, args.sdk)
    sdk = args.sdk.resolve()
    tools = sdk / "build-tools" / args.build_tools
    if not (tools / "aapt2").is_file():
        parser.error(f"install build-tools;{args.build_tools} in {sdk}")

    out = args.output.resolve()
    if args.release:
        out /= "release"
    tests = []
    checks = not args.canvas and not args.release
    if checks:
        tests = sorted((ROOT / "examples/android/tests").glob("*.java"))
        if not tests:
            parser.error("debug UI requires Android instrumentation sources")
    build, ndk_bin = build_native(out, sdk, args.canvas, args.release)

    target = build / ("portico-unsigned.apk" if args.release else "portico.apk")
    package_apk(target, build / "examples/android" / DEMO, tools, ndk_bin, jar,
                canvas=args.canvas, tests=tests, layer=args.validation_layer,
                key=None if args.release else out / "debug.keystore")
    print(target)


if __name__ == "__main__":
    main()
