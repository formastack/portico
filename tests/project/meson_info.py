"""Read the configured build's Meson introspection data."""

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class Build:
    def __init__(self, directory: Path):
        self.directory = directory.resolve()
        self.info = self.directory / "meson-info"
        metadata = json.loads((self.info / "meson-info.json").read_bytes())
        source = Path(metadata["directories"]["source"]).resolve()
        if metadata["error"] or source != ROOT:
            raise ValueError(f"{directory}: reconfigure this checkout with Meson")
        self.options = {o["name"]: o["value"] for o in self.read("buildoptions")
                        if not o.get("subproject")}
        self.system = self.read("machines")["host"]["system"]
        # Feature options can be auto. Use the selected build targets, not
        # installed headers or package files, as the source of truth.
        self.modules = {
            target["name"].removeprefix("portico_") for target in self.read("targets")
            if not target.get("subproject") and target["installed"]
            and target["type"] in {"static library", "shared library"}
        }
        self.ui = "ui" in self.modules

    def read(self, name: str):
        return json.loads((self.info / f"intro-{name}.json").read_bytes())
