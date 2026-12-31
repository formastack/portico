#!/usr/bin/env python3
"""Build and check the Portico Rust NativeActivity example with or without Optics."""

import argparse
import json
from pathlib import Path
import re
import subprocess

from aar import platform_jar, sdk_argument
from build import OPTICS, ROOT, TARGET, build_projects, package_apk, rust_toolchain
from verify import NativeApp, api33_libdir, output, require, verify_elf, verify_exports, verify_imports

PLATFORM = NativeApp("org.portico.platform", "platform_probe", False)
MOBILE = NativeApp("org.portico.mobile", "portico_mobile", True)


def cargo_test_plan(workspace, crates, env):
    """Match Cargo package identities and test targets, including integration tests."""
    metadata = json.loads(subprocess.check_output(
        ["cargo", "metadata", "--locked", "--format-version", "1", "--no-deps"],
        cwd=workspace, env=env, timeout=60))
    plan = {}
    missing = set(crates)
    for package in metadata["packages"]:
        crate = package["name"]
        if crate not in crates:
            continue
        for target in package["targets"]:
            if target["test"] and target["kind"] in (["lib"], ["test"]):
                key = f"{crate}/{target['name']}"
                require(key not in plan.values(), f"ambiguous Cargo test {key}")
                plan[package["id"], target["name"]] = key
                missing.discard(crate)
    require(not missing, f"no Android Rust test targets for {sorted(missing)}")
    return plan


def test_binaries(build, platform_only, libraries):
    """Collect only test executables emitted by this Cargo invocation."""
    tools, env = rust_toolchain(build, None if platform_only else build.parent / "optics-check-sdk")
    env.update(PORTICO_STATIC="0", PORTICO_DYNAMIC="1", OPTICS_STATIC="0", OPTICS_DYNAMIC="1")
    groups = [(ROOT, ("portico-platform", "portico-window", "portico-audio", "portico-gamepad", "portico-android"))]
    if not platform_only:
        groups += [(OPTICS, ("optics-gfx", "optics-text")),
                   (ROOT / "crates", ("portico-ui", "portico-app"))]
    binaries = {}
    linked = set()
    for workspace, crates in groups:
        pending = cargo_test_plan(workspace, crates, env)
        args = [flag for crate in crates for flag in ("-p", crate)]
        if "portico-android" in crates:
            args += ["--features", "portico-android/gamepad"]
        messages = subprocess.check_output(
            ["cargo", "test", "--locked", "--target", TARGET, "--target-dir", build.parent / "cargo-tests",
             "--lib", "--tests", "--no-run", "--message-format=json-render-diagnostics", *args],
            cwd=workspace, env=env, text=True, timeout=900)
        for message in map(json.loads, messages.splitlines()):
            if not message.get("executable") or not message["profile"]["test"]:
                continue
            name = message["target"]["name"]
            key = pending.pop((message["package_id"], name), None)
            require(key and key not in binaries, f"unexpected Cargo test {message['package_id']}/{name}")
            binary = Path(message["executable"])
            dynamic = output(tools / "llvm-readelf", "-d", binary)
            require("(RUNPATH)" not in dynamic and "(RPATH)" not in dynamic,
                    f"host library search path in {key}")
            linked.update(re.findall(r"\(NEEDED\).*?\[(lib(?:optics|portico)_[^\]]+)\]", dynamic))
            binaries[key] = binary
        require(not pending, f"missing Android Rust test binaries for {sorted(pending.values())}")
    require(linked == libraries, f"Rust test SDK dependency mismatch: {sorted(linked ^ libraries)}")
    return binaries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Android output root created by tools/android/build.py")
    parser.add_argument("--platform-only", action="store_true",
                        help="build a native activity using only window, audio and gamepad")
    parser.add_argument("--aar", type=Path, help="package and verify an unsigned APK using this host AAR")
    sdk_argument(parser)
    args = parser.parse_args()
    if args.aar:
        jar = platform_jar(parser, args.sdk)
        if not args.aar.is_file():
            parser.error(f"missing AAR: {args.aar}")
    root = args.output.resolve()
    if args.platform_only:
        if not args.sdk:
            parser.error("set ANDROID_HOME")
        build = build_projects(root, args.sdk, "platform", release=True, platform_only=True)
        workspace, package, example = ROOT, "portico-android", PLATFORM
    else:
        build = root / "ui"
        workspace, package, example = ROOT / "crates", "portico-app", MOBILE
    library = example.library
    tools, env = rust_toolchain(build, None if args.platform_only else root / "optics-ui")
    # Both APKs embed static archives. Override desktop defaults from the
    # linked graphics workspace, just as the SDK tests force shared libraries.
    env.update(PORTICO_STATIC="1", PORTICO_DYNAMIC="0", OPTICS_STATIC="1", OPTICS_DYNAMIC="0")
    target = root / "cargo"
    if args.platform_only:
        features = ["--features", "gamepad"]
    else:
        features = ["--features", "static"]
    subprocess.run(["cargo", "rustc", "--locked", "--target", TARGET,
                    "--target-dir", target, "-p", package, *features, "--example", example.module, "--",
                    "-C", "link-arg=-Wl,--no-undefined,-soname," + library],
                   cwd=workspace, env=env, check=True, timeout=900)
    lib = target / TARGET / "debug/examples" / library
    report = output(tools / "llvm-readelf", "-h", "-lW", "-d", "-n", lib)
    deps = verify_elf(report, library, api33_libdir(tools))
    require("libandroid.so" in deps, "missing Android bindings")
    if args.platform_only:
        require("libaaudio.so" in deps and "libvulkan.so" not in deps, "invalid platform-only dependencies")
    else:
        require("libvulkan.so" in deps, "missing graphics adapter")
    verify_imports(tools, lib.parent, {library: deps})
    symbols = output(tools / "llvm-nm", "-D", "--defined-only", lib)
    verify_exports(symbols, checks=False)
    print(f"Verified Rust NativeActivity in {lib}")
    if args.aar:
        apk = target / (example.module + "-unsigned.apk")
        package_apk(apk, lib, args.sdk.resolve() / "build-tools/36.0.0", tools, jar,
                        app=example, aar=args.aar)
        print(f"Verified {example.package} using {args.aar} in {apk}")


if __name__ == "__main__":
    main()
