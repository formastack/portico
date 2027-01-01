"""Keep personal hardware and signing material outside public workflows."""

from pathlib import Path
import unittest

import yaml

ROOT = Path(__file__).resolve().parents[2]
WORKFLOWS = ROOT / ".github/workflows"
TEMPLATE = "tools/android/ci-android-device.yml"
MODE = "${{ inputs.mode || 'nightly' }}"


def load(path):
    # Preserve the literal "on" key and treat booleans consistently.
    return yaml.load(path.read_bytes(), Loader=yaml.BaseLoader)


LANE = load(ROOT / TEMPLATE)
JOB = LANE["jobs"]["device"]


class AndroidDeviceCI(unittest.TestCase):
    def test_hosted_android_cross_compiles_both_native_test_profiles_without_adb(self):
        steps = load(WORKFLOWS / "android.yml")["jobs"]["android"]["steps"]
        profiles = set()
        packages = set()
        for step in steps:
            for line in step.get("run", "").splitlines():
                args = line.split()
                if "tools/android/check_rust.py" in args:
                    self.assertNotIn("continue-on-error", step)
                    self.assertIn("--aar", args)
                    self.assertEqual(args[args.index("--aar") + 1], "build-android/portico-window.aar")
                    packages.add("platform" if "--platform-only" in args else "paired")
                if "tools/android/check_sdk.py" in args:
                    self.assertNotIn("continue-on-error", step)
                    self.assertIn("--build", args)
                    self.assertIn("--rust-tests", args)
                    self.assertNotIn("--device-report", line)
                    profiles.add("platform" if "--platform-only" in args else "paired")
        self.assertEqual(profiles, {"platform", "paired"})
        self.assertEqual(packages, profiles)

    def test_macos_requires_fresh_manual_approval(self):
        workflow = load(WORKFLOWS / "ci-macos.yml")
        self.assertEqual(set(workflow["on"]), {"workflow_dispatch"})
        approval = workflow["on"]["workflow_dispatch"]["inputs"]["owner_approved"]
        self.assertEqual(approval["type"], "boolean")
        self.assertEqual(approval["required"], "true")
        self.assertEqual(approval["default"], "false")
        self.assertEqual(workflow["permissions"], {"contents": "read"})
        self.assertEqual(set(workflow["jobs"]), {"macos"})
        job = workflow["jobs"]["macos"]
        self.assertNotIn("permissions", job)
        self.assertEqual(job["runs-on"], "macos-26")
        self.assertEqual(" ".join(job["if"].split()),
                         "github.event_name == 'workflow_dispatch' && inputs.owner_approved && "
                         "github.run_attempt == '1'")

    def test_public_workflows_use_only_hosted_runners(self):
        self.assertFalse((WORKFLOWS / "ci-android-device.yml").exists())
        for path in WORKFLOWS.iterdir():
            if path.suffix not in (".yml", ".yaml"):
                continue
            if path.name == "ci-macos.yml":
                # Strictly checked by test_macos_requires_fresh_manual_approval.
                continue
            for name, job in load(path)["jobs"].items():
                with self.subTest(workflow=path.name, job=name):
                    # A self-hosted runner can also be selected by a custom
                    # label, group or matrix value without naming self-hosted.
                    runner = job["runs-on"]
                    if runner == "${{ matrix.runner }}":
                        matrix = job["strategy"]["matrix"]
                        runners = matrix["runner"] + [row["runner"] for row in matrix.get("include", [])
                                                        if "runner" in row]
                    else:
                        runners = [runner]
                    for target in runners:
                        self.assertIsInstance(target, str)
                        self.assertRegex(target, r"^(?:ubuntu-\d\d\.\d\d(?:-arm)?|windows-\d{4})$")

    def test_lint_covers_workflows_and_standalone_template(self):
        steps = load(WORKFLOWS / "checks.yml")["jobs"]["workflow-lint"]["steps"]
        lint = [s for s in steps if s.get("uses", "").startswith("docker://rhysd/actionlint:")]
        args = [s["with"]["args"].split() for s in lint if "if" not in s and "continue-on-error" not in s]
        self.assertTrue(any(all(arg.startswith("-") for arg in call) for call in args))
        self.assertTrue(any(TEMPLATE in call for call in args))

    def test_only_private_default_branch_with_nightly_opt_in(self):
        self.assertEqual(set(LANE["on"]), {"workflow_dispatch", "schedule"})
        self.assertEqual(LANE["on"]["schedule"], [{"cron": "17 18 * * *"}])
        inputs = LANE["on"]["workflow_dispatch"]["inputs"]
        self.assertEqual(set(inputs), {"mode"})
        self.assertEqual(inputs["mode"]["type"], "choice")
        self.assertEqual(inputs["mode"]["options"], ["check", "calibrate", "nightly"])
        self.assertEqual(inputs["mode"]["default"], "check")
        self.assertEqual(inputs["mode"]["required"], "true")
        # A skipped schedule must not be mistaken for a failed or missing
        # result from the most recent explicitly requested nightly.
        self.assertEqual(LANE["run-name"],
                         "Android ${{ inputs.mode || (vars.OPTICS_ANDROID_DEVICE_NIGHTLY == 'true' "
                         "&& 'nightly') || 'disabled' }}")
        self.assertEqual(" ".join(JOB["if"].split()),
                         "github.event.repository.private && "
                         "github.ref == format('refs/heads/{0}', github.event.repository.default_branch) && "
                         "(github.event_name == 'workflow_dispatch' || "
                         "(github.event_name == 'schedule' && vars.OPTICS_ANDROID_DEVICE_NIGHTLY == 'true'))")
        self.assertEqual(set(LANE["jobs"]), {"device"})
        self.assertEqual(LANE["permissions"], {"contents": "read"})
        self.assertNotIn("permissions", JOB)
        self.assertEqual(JOB["runs-on"], ["self-hosted", "linux", "x64", "optics-android"])
        self.assertEqual(JOB["timeout-minutes"], "330")
        self.assertEqual(JOB["concurrency"], {"group": "optics-android-device", "cancel-in-progress": "false"})

    def test_only_main_is_checked_and_only_a_completed_matrix_is_uploaded(self):
        optics, portico, revision, probe, upload = JOB["steps"]
        self.assertNotIn("continue-on-error", JOB)
        for step in JOB["steps"]:
            self.assertNotIn("continue-on-error", step)
            self.assertNotIn("if", step)
        for name, checkout in (("optics", optics), ("portico", portico)):
            self.assertEqual(checkout["uses"], "actions/checkout@3d3c42e5aac5ba805825da76410c181273ba90b1")
            self.assertEqual(checkout["with"], {"repository": "formastack/" + name, "ref": "main",
                                                "path": name, "persist-credentials": "false"})
        self.assertEqual(revision["id"], "optics")
        self.assertEqual(revision["run"].splitlines(),
                         ["set -euo pipefail", "commit=$(git -C optics rev-parse HEAD)",
                          'echo "commit=$commit" >> "$GITHUB_OUTPUT"'])
        self.assertEqual(probe["env"], {"MODE": MODE, "TMPDIR": "${{ runner.temp }}"})
        self.assertEqual(probe["run"].strip(),
                         'python3 -B portico/tools/android/matrix.py --mode "$MODE" --report "$RUNNER_TEMP/matrix.json"')
        self.assertEqual(upload["uses"], "actions/upload-artifact@cf430e030ddbb5b0abf93d22962f4752f3646cd9")
        self.assertEqual(upload["with"], {
            "name": "android-" + MODE + "-${{ steps.optics.outputs.commit }}-${{ github.run_attempt }}",
            "path": "${{ runner.temp }}/matrix.json",
            "if-no-files-found": "error", "retention-days": "14"})


if __name__ == "__main__":
    unittest.main()
