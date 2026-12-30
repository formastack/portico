"""Device qualification must fail closed without needing a phone for these tests."""

import argparse
import json
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import check_sdk
import qualify
from verify import ACTIVITY, PACKAGE


class NativeRunner(unittest.TestCase):
    runner = staticmethod(runpy.run_path(str(qualify.ROOT / "tests/android/run.py"))["run"])

    @patch.dict(os.environ, clear=True)
    @patch("subprocess.check_output")
    @patch("subprocess.run")
    def test_staged_sdk_must_be_used_without_fallback(self, run, output):
        with tempfile.TemporaryDirectory() as tmp:
            os.environ["OPTICS_ANDROID_TEST_LIBDIR"] = tmp
            for libs in ((), ("build/liboptics_gfx.so",)):
                with self.assertRaisesRegex(SystemExit, "Incomplete staged"):
                    self.runner("test_device", *libs)
            output.assert_not_called()
            installed = Path(tmp) / "liboptics_gfx.so"
            installed.touch()
            output.side_effect = ["phone", "/data/local/tmp/optics.A1bc23D4"]
            self.runner("test_device", "build/liboptics_gfx.so")
            self.assertEqual(run.call_args_list[0].args[0][3], installed)

    @patch.dict(os.environ, clear=True)
    @patch("subprocess.check_output")
    @patch("subprocess.run")
    def test_missing_target_or_invalid_directory_never_pushes_or_removes_files(self, run, output):
        for responses in (["unknown"], ["phone", "/data/local/tmp/"], ["phone", "/data/local/tmp/optics.12345678/.."]):
            output.side_effect = responses
            with self.assertRaises(SystemExit):
                self.runner("test_format")
        with self.assertRaises(SystemExit):
            self.runner("test_bad;command")
        run.assert_not_called()

    @patch.dict(os.environ, clear=True)
    @patch("subprocess.check_output")
    @patch("subprocess.run")
    def test_skip_timeout_and_push_failure_are_fatal_and_cleaned_up(self, run, output):
        remote = "/data/local/tmp/optics.A1bc23D4"
        for error, push_ok in ((subprocess.CalledProcessError(77, "native"), True),
                               (subprocess.TimeoutExpired("native", 70), True),
                               (subprocess.CalledProcessError(1, "push"), False)):
            run.reset_mock()
            output.side_effect = ["phone", remote]
            run.side_effect = ([None] if push_ok else []) + [error, None]
            with self.assertRaises(type(error)):
                self.runner("test_device", "liboptics_gfx.so")
            self.assertEqual(os.environ["ANDROID_SERIAL"], "phone")
            self.assertEqual(run.call_args.args[0][1:], ["shell", "rm", "-rf", remote])
            self.assertTrue(all(c.kwargs["check"] and c.kwargs["timeout"] for c in run.call_args_list))
            if push_ok:
                self.assertIn("OPTICS_TEST_REQUIRE_GPU=1", run.call_args_list[1].args[0][-1])


class Qualification(unittest.TestCase):
    @patch("qualify.exercise")
    @patch("qualify.native_suite")
    def test_incomplete_native_coverage_stops_before_activity_install(self, suite, exercise):
        evidence = qualify.evidence
        names = sorted(evidence.CORE_TESTS | evidence.UPPER_TESTS)
        libraries = dict.fromkeys(evidence.SDK_LIBRARIES, "a" * 64)
        for passed, hashes in ((names[:-1], libraries), (names + names, libraries),
                               (names, {}), (names, dict.fromkeys(libraries, "invalid"))):
            suite.return_value = {"passed": passed, "libraries": hashes}
            with self.assertRaises(SystemExit):
                qualify.exercise_device(None, None, {("canvas", False): (None, None)}, None)
        exercise.assert_not_called()

    def test_every_planned_native_test_must_pass_once(self):
        plan = [{"name": name, "suite": ["optics:android"]} for name in ("wsi", "canvas_render")]
        results = [{"name": "android - optics:" + t["name"], "returncode": 0, "result": "OK",
                    "env": {"private": "must not be included"}} for t in plan]
        self.assertEqual(check_sdk.native_results(plan, reversed(results)), ["canvas_render", "wsi"])
        failures = [([], []), (plan, []), (plan, results[:1]), (plan, results + results),
                    (plan, results[:1] * 2), (plan, [results[0], dict(results[1], result="SKIP")]),
                    (plan, [results[0], dict(results[1], returncode=77)])]
        for declared, observed in failures:
            with self.subTest(results=observed), self.assertRaises(SystemExit):
                check_sdk.native_results(declared, observed)

    @patch("check_sdk.subprocess.run")
    def test_both_projects_contribute_unique_qualified_tests(self, run):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)

            def write_results(cmd, **kwargs):
                tree = cmd[3]
                project = "optics" if tree.name == "optics-check-sdk" else "portico"
                name = "device" if project == "optics" else "textedit"
                base = cmd[cmd.index("--logbase") + 1]
                self.assertEqual(kwargs["env"]["OPTICS_ANDROID_TEST_LIBDIR"], str(root))
                (tree / "meson-info").mkdir(parents=True)
                (tree / "meson-logs").mkdir()
                (tree / "meson-info/intro-tests.json").write_text(
                    json.dumps([{"name": name, "suite": [project + ":android"]}]))
                (tree / "meson-logs" / (base + ".json")).write_text(json.dumps(
                    {"name": "android - " + project + ":" + name, "returncode": 0, "result": "OK"}))

            run.side_effect = write_results
            result = check_sdk.native_suite(root / "check-sdk", root)
            self.assertEqual(result["passed"], ["device", "textedit"])
            self.assertEqual(run.call_count, 2)

    def test_reject_incomplete_or_unrelated_device_evidence(self):
        args = argparse.Namespace(cycles=2, soak_seconds=10, frame_times=True)
        apk = Path(__file__)
        record = dict(apk_sha256=qualify.digest(apk), component=PACKAGE + "/" + ACTIVITY,
                      gpu="test (validation=on)", services_and_injected_loss=True,
                      pixels=True, keyboard=True, process_restart=True, detachments=2, configurations=5,
                      transitions=[{"from": 0, "to": 90, "generation": 3},
                                   {"from": 90, "to": 0, "generation": 5}],
                      animation_samples=[{"seconds": 1}, {"seconds": 10}], presentation=None)
        qualify.check_run(record, "ui", False, apk, args)
        for key, invalid in dict(apk_sha256="other", component="unrelated", gpu="validation=off",
                                 services_and_injected_loss=False, pixels=False, keyboard=False,
                                 process_restart=False, detachments=1, configurations=4,
                                 transitions=2 * record["transitions"][:1],
                                 animation_samples=[{"seconds": 1}, {"seconds": 9}]).items():
            with self.subTest(field=key), self.assertRaises(SystemExit):
                qualify.check_run({**record, key: invalid}, "ui", False, apk, args)
        release = dict(record, gpu="test (validation=off)", services_and_injected_loss=False)
        with self.assertRaisesRegex(SystemExit, "timings"):
            qualify.check_run(release, "ui", True, apk, args)

    @patch("qualify.shell")
    @patch("qualify.run")
    @patch("qualify.script", side_effect=subprocess.TimeoutExpired("smoke", 2))
    def test_streams_complete_apk_and_stops_only_demo_on_timeout(self, _script, run, shell):
        args = argparse.Namespace(cycles=2, soak_seconds=5, frame_times=False)
        with self.assertRaises(subprocess.TimeoutExpired):
            qualify.exercise(Path("demo.apk"), "canvas", False, args)
        run.assert_called_once_with(qualify.ADB, "install", "-r", "--streaming", Path("demo.apk"), timeout=120)
        shell.assert_called_once_with("am", "force-stop", PACKAGE)

    @patch.dict(os.environ, ANDROID_HOME="/unused")
    @patch("qualify.qualify", side_effect=SystemExit("device missing"))
    def test_failure_publishes_nothing_and_never_reuses_reports(self, run):
        with tempfile.TemporaryDirectory() as tmp:
            report = Path(tmp) / "result.json"
            argv = ["qualify.py", tmp, "--validation-layer", "layer.so", "--report", str(report)]
            with patch("sys.argv", argv), patch("sys.stderr"):
                with self.assertRaisesRegex(SystemExit, "device missing"):
                    qualify.main()
                self.assertFalse(report.exists())
                report.write_bytes(b"previous")
                with self.assertRaises(SystemExit):
                    qualify.main()
                self.assertEqual(report.read_bytes(), b"previous")
                run.assert_called_once()


if __name__ == "__main__":
    unittest.main()
