"""Print the Optics commit shared by the graphics bindings and native CI."""

import argparse
import re
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CRATES = ROOT / "crates"
REPOSITORY = "https://github.com/formastack/optics"


def native_requirement():
    project = (ROOT / "meson.build").read_text(encoding="utf-8")
    match = re.search(r"^optics_pkg_version\s*=\s*'(=[0-9]+\.[0-9]+\.[0-9]+)'", project, re.M)
    if not match:
        raise ValueError("meson.build: expected an exact optics_pkg_version pin")
    return match.group(1)


def optics_revision(dependencies, lock=None):
    """Validate the manifest first, then the unpatched graph when supplied."""
    sdk = {name: spec for name, spec in dependencies.items() if name.startswith("optics-")}
    gfx = sdk.get("optics-gfx")
    revision = gfx.get("rev") if isinstance(gfx, dict) else None
    if not isinstance(revision, str) or not re.fullmatch("[0-9a-f]{40}", revision):
        raise ValueError("crates/Cargo.toml: optics-gfx requires a full Git revision")
    requirement = native_requirement()
    for name, spec in sdk.items():
        if not isinstance(spec, dict) or spec.get("git") != REPOSITORY or spec.get("rev") != revision:
            raise ValueError(f"crates/Cargo.toml: {name} must use {REPOSITORY} at {revision}")
        if spec.get("version") != requirement:
            raise ValueError(f"crates/Cargo.toml: {name} must use {requirement} to match Meson")
    if lock is not None:
        source = f"git+{REPOSITORY}?rev={revision}#{revision}"
        missing = set(sdk)
        for package in lock["package"]:
            name = package["name"]
            if not name.startswith("optics-"):
                continue
            if package.get("source") != source:
                raise ValueError(f"crates/Cargo.lock: {name} does not use {source}")
            if "=" + package["version"] != requirement:
                raise ValueError(f"crates/Cargo.lock: {name} must use {requirement}")
            missing.discard(name)
        if missing:
            raise ValueError(f"crates/Cargo.lock: missing {sorted(missing)}")
    return revision


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--locked", action="store_true", help="require an unpatched graphics lockfile")
    args = parser.parse_args()
    manifest = tomllib.loads((CRATES / "Cargo.toml").read_text(encoding="utf-8"))
    lock = tomllib.loads((CRATES / "Cargo.lock").read_text(encoding="utf-8")) if args.locked else None
    try:
        print(optics_revision(manifest["workspace"]["dependencies"], lock))
    except ValueError as error:
        parser.error(str(error))
