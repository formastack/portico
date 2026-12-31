#!/usr/bin/env python3
"""Run an offline Linux Rust client against both variants of the installed SDKs."""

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
from optics_revision import CRATES, REPOSITORY, optics_revision


def write_client(work, env):
    workspace = tomllib.loads((CRATES / "Cargo.toml").read_text())["workspace"]
    deps = workspace["dependencies"]
    revision = optics_revision(deps)
    source = f'git = "{REPOSITORY}", rev = "{revision}"'
    app = json.dumps(str(CRATES / "portico-app"))
    (work / "Cargo.toml").write_text(f"""[package]
name = "consumer"
version = "0.1.0"
edition = "2024"

[dependencies]
portico-app = {{ path = {app} }}
optics-gfx = {{ {source} }}

[build-dependencies]
optics-build = {{ {source} }}
""")
    (work / "build.rs").write_text("""fn main() {
    optics_build::relay_rpaths(&["DEP_PORTICO_APP_RS_RPATHS"], false);
}
""")
    (work / "src").mkdir()
    (work / "src/main.rs").write_text(f"""use portico_app::{{Config, HeadlessApp, HeadlessConfig}};

fn main() {{
    assert_eq!(portico_app::version(), "{workspace['package']['version']}");
    assert_eq!(optics_gfx::version(), "{deps['optics-gfx']['version'].removeprefix('=')}");
    let config = Config::new("SDK test").unwrap().size(160, 100);
    let mut app = HeadlessApp::builder(config, HeadlessConfig::cpu())
        .on_start(|host| {{
            let device: Option<&optics_gfx::Device> = host.try_optics_gfx_device();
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
    env.update(PORTICO_USE_INSTALLED="1", OPTICS_USE_INSTALLED="1", PKG_CONFIG_SYSROOT_DIR=str(sdk),
               PKG_CONFIG_PATH=os.pathsep.join(str(path) for path in sdk.rglob("pkgconfig")),
               CARGO_TARGET_DIR=str(work / "target"))
    write_client(work, env)
    binary = work / "target/debug/consumer"
    for features in ([], ["--features", "portico-app/static"]):
        print("Checking static SDKs" if features else "Checking shared SDKs", flush=True)
        subprocess.run(["cargo", "build", "--frozen", *features], cwd=work, env=env, check=True, timeout=600)
        # Run directly, without Cargo's library path, to exercise the rpath relay.
        subprocess.run([binary], cwd=work, env=env, check=True, timeout=30)
        linked = subprocess.check_output(["ldd", binary], env=env, text=True, timeout=30)
        libs = {line.split(".so")[0]: line for line in map(str.strip, linked.splitlines())
                if line.startswith(("libportico_", "liboptics_"))}
        expected = set() if features else {
            "libportico_app", "libportico_render", "libportico_ui", "libportico_window",
            "liboptics_gfx", "liboptics_text",
        }
        if libs.keys() != expected or any(f" => {sdk}/" not in line for line in libs.values()):
            raise SystemExit(f"Expected {sorted(expected)} from {sdk}, got\n{linked}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("portico_build", nargs="?", default="build")
    parser.add_argument("optics_build", nargs="?", default="../optics/build")
    args = parser.parse_args()
    with TemporaryDirectory() as temp:
        check_client(Path(temp), [args.optics_build, args.portico_build])
