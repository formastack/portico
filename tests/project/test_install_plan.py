"""Check the installed headers and library inputs in this Meson build."""

import re
import sys
import unittest
from pathlib import Path

from meson_info import ROOT, Build

sys.path.insert(0, str(ROOT / "tools"))
from c_source import is_library_test
from check_library_purity import LIBRARY_DEPENDENCIES, LIBRARY_REQUIREMENTS


def package_names(modules: set[str]) -> set[str]:
    return {("optics-" if mod in {"gfx", "text"} else "portico-") + mod for mod in modules}


def expected_headers(root: Path, build: Build) -> dict[Path, Path]:
    expected = {}
    directories = [root / "libs" / mod / "include" for mod in build.modules]
    directories.append(root / "include")
    for directory in directories:
        for header in directory.rglob("*.h"):
            relative = header.relative_to(directory)
            if build.system != "android" and relative.as_posix() == "portico/window/android.h":
                continue
            expected[header.resolve()] = Path("{includedir}") / relative
    return expected


class InstallPlan(unittest.TestCase):
    def test_selected_modules(self):
        build = Build(build_dir)
        self.assertIn("window", build.modules)
        self.assertLessEqual(build.modules, set(LIBRARY_REQUIREMENTS))
        for name in ("render", "audio", "gamepad"):
            option = build.options[name]
            if option != "auto":
                self.assertEqual(name in build.modules, option == "enabled", name)
        self.assertEqual("app" in build.modules, build.ui)
        if build.ui:
            self.assertTrue(build.options["ui"])
            self.assertIn("render", build.modules)
        if build.options["render"] == "enabled":
            self.assertEqual(build.ui, build.options["ui"])

    def test_android_device_suite(self):
        build = Build(build_dir)
        if build.system != "android" or not build.options.get("tests"):
            return
        cases = [t for t in build.read("tests") if "portico:android" in t["suite"]]
        names = {case["name"] for case in cases}
        self.assertEqual(len(names), len(cases))
        required = {"native_headless", "capability", "android_recovery", "platform_input",
                    "a11y_util", "sdk_versions"}
        self.assertFalse(required - names, required - names)
        for module, tests in {
            "audio": {"audio_api", "audio_queue", "audio_aaudio"},
            "gamepad": {"gamepad_connections"},
            "ui": {"textedit", "clipboard", "a11y_activate", "app_driver", "app_headless_gpu"},
        }.items():
            self.assertEqual(tests & names, tests if module in build.modules else set())
        for case in cases:
            with self.subTest(test=case["name"]):
                self.assertFalse(case["is_parallel"])
                self.assertEqual(Path(case["cmd"][1]).resolve(), ROOT / "tests/android/run.py")
                self.assertEqual(Path(case["cmd"][2]).name, "test_" + case["name"])
                if case["name"] == "sdk_versions" and build.options["default_library"] != "static":
                    libraries = {f"libportico_{name}.so" for name in build.modules}
                    if "render" in build.modules:
                        libraries.add("liboptics_gfx.so")
                    if build.ui:
                        libraries.add("liboptics_text.so")
                    self.assertEqual({Path(p).name for p in case["cmd"][3:]}, libraries)

    def test_linux_shared_library_graph(self):
        build = Build(build_dir)
        if build.system != "linux" or build.options["default_library"] == "static":
            return
        # Meson expands declare_dependency transitively on the linker line.
        # Compare its inputs before --as-needed can hide an unwanted edge.
        targets = {t["name"]: t for t in build.read("targets")
                   if not t.get("subproject") and t["type"] == "shared library"
                   and t["installed"]}
        expected = {f"portico_{mod}": mod for mod in build.modules}
        self.assertEqual(set(targets), expected.keys())
        outputs = {Path(t["filename"][0]).name: expected[name] for name, t in targets.items()}
        for name, target in targets.items():
            inputs = {Path(arg).name for group in target["target_sources"] if "linker" in group
                      for arg in group["parameters"]}
            with self.subTest(library=name):
                linked = {outputs[path] for path in inputs & outputs.keys()}
                for arg in inputs:
                    match = re.fullmatch(r"(?:-l|lib)optics_([a-z]+)(?:\.so[.0-9]*|\.a)?", arg)
                    if match:
                        linked.add(match.group(1))
                self.assertEqual(linked, LIBRARY_DEPENDENCIES[expected[name]])

    def test_package_boundaries(self):
        build = Build(build_dir)
        packages = {f"portico-{mod}" for mod in build.modules}
        packages.add("portico")
        installed = {Path(source).stem: Path(source)
                     for source, item in build.read("install_plan").get("data", {}).items()
                     if source.endswith(".pc") and not item.get("subproject")}
        self.assertEqual(set(installed), packages)
        for package, path in installed.items():
            flags = path.read_text(encoding="utf-8").splitlines()
            requires = next((line for line in flags if line.startswith("Requires:")), "")
            sdk_name = r"(?:optics|portico)(?:-[a-z]+)?"
            direct = set(re.findall(sdk_name, requires))
            private = {dep for line in flags if line.startswith("Requires.private:")
                       for dep in re.findall(sdk_name, line)}
            if package == "portico":
                expected = packages - {"portico"}
                allowed = expected.copy()
                for module in build.modules:
                    allowed.update(package_names(LIBRARY_DEPENDENCIES[module]))
                features = set(re.findall(r"-DPORTICO_HAVE_([A-Z]+)=1\b", "\n".join(flags)))
                self.assertEqual(features, {mod.upper() for mod in build.modules})
            else:
                module = package.removeprefix("portico-")
                expected = package_names(LIBRARY_REQUIREMENTS[module])
                allowed = package_names(LIBRARY_DEPENDENCIES[module])
            with self.subTest(package=package):
                if build.system == "android":
                    for line in flags:
                        if line.startswith("Libs"):
                            self.assertNotRegex(line, r"\s(?:-L)?(?:/|[A-Za-z]:[\\/])")
                # Meson folds private linker inputs into Requires for a static
                # SDK. Only transitive dependencies may appear as extra edges.
                self.assertLessEqual(direct | private, allowed)
                if build.options["default_library"] == "static":
                    self.assertLessEqual(expected, direct)
                else:
                    self.assertEqual(direct, expected)
                for dep in expected:
                    self.assertRegex(requires, rf"\b{dep}\s*=\s*\d+\.\d+\.\d+\b")

    def test_installed_libraries_exclude_tests(self):
        for target in Build(build_dir).read("targets"):
            if target.get("subproject") or not target["installed"] or not target["type"].endswith(" library"):
                continue
            for group in target["target_sources"]:
                for source in group.get("sources", []):
                    path = Path(source).resolve()
                    if path.is_relative_to(ROOT):
                        relative = path.relative_to(ROOT)
                        with self.subTest(library=target["name"], source=relative):
                            self.assertFalse(relative.parts[0] == "tests" or is_library_test(relative))

    def test_android_framework_sources(self):
        build = Build(build_dir)
        plan = build.read("install_plan")
        for category, relative in [("install_subdirs", "java"), ("data", "consumer-rules.pro")]:
            source = ROOT / "libs/window/android" / relative
            entry = plan.get(category, {}).get(str(source))
            with self.subTest(source=source):
                if build.system == "android":
                    self.assertIsNotNone(entry)
                    self.assertEqual(entry["destination"], "{datadir}/portico/android/" + relative)
                else:
                    self.assertIsNone(entry)

    def test_public_headers(self):
        build = Build(build_dir)
        expected = expected_headers(ROOT, build)
        actual = {Path(source).resolve(): Path(item["destination"])
                  for source, item in build.read("install_plan").get("headers", {}).items()
                  if not item.get("subproject")}
        for source in sorted(expected.keys() | actual.keys()):
            with self.subTest(header=source):
                self.assertEqual(actual.get(source), expected.get(source))


if __name__ == "__main__":
    build_dir = Path(sys.argv.pop(1))
    unittest.main()
