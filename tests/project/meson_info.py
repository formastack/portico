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
        self.ui = self.options["ui"]
        self.modules = {"window", "ui", "app"} if self.ui else {"window"}

    def read(self, name: str):
        return json.loads((self.info / f"intro-{name}.json").read_bytes())
