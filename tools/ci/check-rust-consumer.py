#!/usr/bin/env python3
"""Check installed SDKs and per-component Cargo builds with an offline Linux client."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from optics_revision import CRATES, optics_revision


def write_client(work, env):
    workspace = tomllib.loads((CRATES / "Cargo.toml").read_text())["workspace"]
    deps = workspace["dependencies"]
    builder = json.dumps(str(CRATES / "portico-build"))
    app = json.dumps(str(CRATES / "portico-app"))
    (work / "Cargo.toml").write_text(f"""[package]
name = "consumer"
version = "0.1.0"
edition = "2024"

[dependencies]
portico-app = {{ path = {app} }}

[build-dependencies]
portico-build = {{ path = {builder} }}
""")
    (work / "build.rs").write_text("""fn main() {
    portico_build::relay("APP_RS");
}
""")
    (work / "src").mkdir()
    (work / "src/main.rs").write_text(f"""use portico_app::{{Config, HeadlessApp, HeadlessConfig}};

fn main() {{
    assert_eq!(portico_app::version(), "{workspace['package']['version']}");
    assert_eq!(portico_app::gfx::version(), "{deps['optics-gfx']['version'].removeprefix('=')}");
    let config = Config::new("SDK test").unwrap().size(160, 100);
    let mut app = HeadlessApp::builder(config, HeadlessConfig::cpu())
        .on_start(|host| {{
            let device: Option<&portico_app::gfx::Device> = host.try_optics_gfx_device();
            device.is_none()
        }})
        .start(|frame, _| frame.label("Hello")).unwrap();
    app.step(1.0 / 60.0).unwrap();
    assert_eq!(app.read_pixels().unwrap().len(), 160 * 100 * 4);
}}
""")
    # Keep the workspace resolutions and let Cargo add the external root
    # package and prune unused dev dependencies in the temporary lock only.
    shutil.copyfile(CRATES / "Cargo.lock", work / "Cargo.lock")
    subprocess.run(["cargo", "tree", "--offline", "--depth", "1"],
                   cwd=work, env=env, check=True, timeout=60)
    optics_revision(deps, tomllib.loads((work / "Cargo.lock").read_text()))


def check_client(work, builds):
    sdk = work / "sdk"
    for build in builds:
        subprocess.run(["meson", "install", "-C", build, "--no-rebuild", "--quiet", "--destdir", sdk],
                       check=True, timeout=120)
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("OPTICS_", "PORTICO_", "PKG_CONFIG_"))}
    env.pop("LD_LIBRARY_PATH", None)
    env["CARGO_TARGET_DIR"] = str(work / "target")
    installed = dict(env, PORTICO_USE_INSTALLED="1", OPTICS_USE_INSTALLED="1",
                     PKG_CONFIG_SYSROOT_DIR=str(sdk),
                     PKG_CONFIG_PATH=os.pathsep.join(str(path) for path in sdk.rglob("pkgconfig")))
    write_client(work, installed)
    check_linkage(work, installed, sdk, sdk)

    # Use a source-only tree to avoid picking the SDK built by an earlier CI step.
    source = work / "source"
    source.mkdir()
    for file in ("meson.build", "meson_options.txt"):
        shutil.copyfile(CRATES.parent / file, source / file)
    shutil.copytree(CRATES.parent / "libs", source / "libs")
    optics = Path(builds[0]).resolve()
    env.update(PORTICO_SOURCE_DIR=str(source), OPTICS_BUILD_DIR=str(optics))
    check_linkage(work, env, work / "target", optics)

    # Every -sys crate owns exactly one component per requested link mode.
    for suffix in (".a", ".so"):
        files = sorted(p.name for p in (work / "target").rglob(f"libportico_*{suffix}"))
        expected = [f"libportico_{name}{suffix}" for name in ("app", "render", "ui", "window")]
        if files != expected:
            raise SystemExit(f"Expected {expected} once each, got {files}")


def check_incremental(work, env, features):
    # Generated libraries and package metadata must stay fresh on repeat builds.
    build = work / "target/debug/build"
    files = [path for path in build.rglob("*")
             if path.name == "build.ninja" or path.suffix in (".pc", ".a", ".so")]
    before = {path: path.stat().st_mtime_ns for path in files}
    output = subprocess.check_output(
        ["cargo", "build", "--frozen", "--message-format=json", *features],
        cwd=work, env=env, text=True, timeout=120)
    for message in map(json.loads, output.splitlines()):
        if message["reason"] == "compiler-artifact" and not message["fresh"]:
            name = message["target"]["name"]
            raise SystemExit(f"Unexpected rebuild of {name} on repeat build")
    for path, mtime in before.items():
        if path.stat().st_mtime_ns != mtime:
            raise SystemExit(f"Unexpected native rebuild of {path}")


def check_linkage(work, env, portico, optics):
    binary = work / "target/debug/consumer"
    for features in ([], ["--features", "portico-app/static"]):
        print("Checking", "static" if features else "shared", "link against", portico, flush=True)
        subprocess.run(["cargo", "build", "--frozen", *features], cwd=work, env=env, check=True, timeout=600)
        if "PORTICO_SOURCE_DIR" in env:
            check_incremental(work, env, features)
        # Run directly, without Cargo's library path, to exercise the rpath relay.
        subprocess.run([binary], cwd=work, env=env, check=True, timeout=30)
        linked = subprocess.check_output(["ldd", binary], env=env, text=True, timeout=30)
        libs = {line.split(".so")[0]: line for line in map(str.strip, linked.splitlines())
                if line.startswith(("libportico_", "liboptics_"))}
        expected = set() if features else {
            "libportico_app", "libportico_render", "libportico_ui", "libportico_window",
            "liboptics_gfx", "liboptics_text",
        }
        if libs.keys() != expected:
            raise SystemExit(f"Expected {sorted(expected)}, got\n{linked}")
        for name, line in libs.items():
            root = optics if name.startswith("liboptics_") else portico
            if f" => {root}/" not in line:
                raise SystemExit(f"Expected {name} from {root}, got {line}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("portico_build", nargs="?", default="build")
    parser.add_argument("optics_build", nargs="?", default="../optics/build")
    args = parser.parse_args()
    with TemporaryDirectory() as temp:
        check_client(Path(temp), [args.optics_build, args.portico_build])
