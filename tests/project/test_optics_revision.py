"""Exercise the graphics SDK selection without Git, Cargo or an Optics checkout."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from optics_revision import REPOSITORY, native_requirement, optics_revision


class GraphicsRevision(unittest.TestCase):
    def setUp(self):
        self.rev = "a" * 40
        pin = native_requirement()
        source = f"git+{REPOSITORY}?rev={self.rev}#{self.rev}"
        self.deps = {name: dict(git=REPOSITORY, rev=self.rev, version=pin)
                     for name in ("optics-build", "optics-gfx", "optics-gfx-sys")}
        self.lock = {"package": [dict(name=name, source=source, version=pin[1:]) for name in self.deps]}

    def test_one_sdk_with_independent_client_version(self):
        self.lock["package"].append(dict(name="portico-app", version="8.3.1"))
        self.assertEqual(optics_revision(self.deps, self.lock), self.rev)

    def test_local_patch_is_only_valid_outside_release_checks(self):
        self.lock["package"][0].pop("source")
        self.assertEqual(optics_revision(self.deps), self.rev)
        with self.assertRaisesRegex(ValueError, "Cargo.lock"):
            optics_revision(self.deps, self.lock)

    def test_manifest_drift(self):
        for spec in ({"rev": "aabb"}, {"rev": "b" * 40}, {"git": "other"}, {"version": "=9.0.0"}):
            with self.subTest(spec=spec), self.assertRaisesRegex(ValueError, "Cargo.toml"):
                optics_revision({**self.deps, "optics-gfx": self.deps["optics-gfx"] | spec})

    def test_stale_missing_or_transitive_lock_entries(self):
        packages = self.lock["package"]
        for entries in (packages[:-1], [*packages, packages[0] | {"source": "other"}],
                        [*packages, packages[0] | {"name": "optics-text", "version": "9.0.0"}]):
            with self.subTest(entries=entries), self.assertRaisesRegex(ValueError, "Cargo.lock"):
                optics_revision(self.deps, {"package": entries})


if __name__ == "__main__":
    unittest.main()
