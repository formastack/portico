"""Check Portico version lockstep and the separate Optics ABI pin."""

import re
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def check_pins(label: str, deps: dict, version: str, optics_pin: str) -> list[str]:
    errors = []
    for key, spec in deps.items():
        if isinstance(spec, str):
            spec = {"version": spec}
        if spec.get("workspace"):
            continue
        name = spec.get("package", key)
        pin = spec.get("version")
        if name.startswith("optics-"):
            if pin != optics_pin:
                errors.append(f"{label}: {name} pins {pin!r}, expected {optics_pin}")
        elif "path" in spec and pin and pin not in {version, "=" + version}:
            errors.append(f"{label}: {name} pins {pin}, expected {version}")
    return errors


def check_workspace(version: str, manifest: dict) -> list[str]:
    workspace = manifest["workspace"]
    shared = workspace.get("dependencies", {})
    project = (ROOT / "meson.build").read_text(encoding="utf-8")
    match = re.search(r"^optics_pkg_version\s*=\s*'(=[0-9]+\.[0-9]+\.[0-9]+)'", project, re.M)
    if not match:
        return ["meson.build: expected an exact optics_pkg_version pin"]
    optics_pin = match.group(1)
    errors = check_pins("Cargo.toml", shared, version, optics_pin)
    members = {path for pattern in workspace["members"] for path in ROOT.glob(pattern)}
    for mod in ("window", "ui", "app"):
        for suffix in ("", "-sys"):
            path = ROOT / "crates" / f"portico-{mod}{suffix}"
            if not (path / "Cargo.toml").is_file():
                errors.append(f"{path.relative_to(ROOT)}: missing Rust binding")
    for path in sorted(ROOT.glob("crates/*/Cargo.toml")):
        with path.open("rb") as stream:
            crate = tomllib.load(stream)
        label = str(path.relative_to(ROOT))
        if path.parent not in members:
            errors.append(f"{label}: not in Cargo workspace")
        name = crate["package"]["name"]
        if not name.startswith("portico-") or name != path.parent.name:
            errors.append(f"{label}: expected portico package matching directory, got {name}")
        declared = crate.get("package", {}).get("version")
        if declared not in ({"workspace": True}, version):
            errors.append(f"{label}: package version {declared!r} does not match workspace {version}")
        for table in [crate, *crate.get("target", {}).values()]:
            for section in ("dependencies", "dev-dependencies", "build-dependencies"):
                deps = table.get(section, {})
                errors += check_pins(label, deps, version, optics_pin)
    return errors


if __name__ == "__main__":
    version, = sys.argv[1:]
    with (ROOT / "Cargo.toml").open("rb") as stream:
        manifest = tomllib.load(stream)
    actual = manifest["workspace"]["package"]["version"]
    errors = check_workspace(version, manifest)
    if actual != version:
        errors.append(f"Cargo.toml: workspace version {actual} differs from Meson {version}")
    if errors:
        sys.exit("\n".join(errors))
