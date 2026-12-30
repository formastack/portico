#!/usr/bin/env python3
"""Build and exercise both Portico demos and the native suite on one dedicated device."""

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import uuid

from build import sign_debug
from optics_lab import ROOT, OPTICS, evidence
from check_sdk import build_sdk, staged_sdk
from smoke import ADB, pin_device, shell
from verify import PACKAGE, require

HERE = Path(__file__).resolve().parent


def run(*args, timeout):
    subprocess.run(args, cwd=ROOT, check=True, timeout=timeout)


def script(name, *args, timeout):
    run(sys.executable, "-B", HERE / name, *args, timeout=timeout)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def revision():
    def git(tree, *args):
        return subprocess.check_output(["git", *args], text=True, cwd=tree, timeout=15).strip()

    return {"commit": git(OPTICS, "rev-parse", "HEAD"),
            "portico_commit": git(ROOT, "rev-parse", "HEAD"),
            "dirty": any(git(tree, "status", "--porcelain") for tree in (OPTICS, ROOT))}


def native_results(plan, results):
    """Meson can succeed with no tests or with skipped tests. Require every configured test."""
    names = [test["name"] for test in plan if {"optics:android", "portico:android"}.intersection(test["suite"])]
    require(names, "no native tests registered")
    passed = []
    for test in results:
        require(test["result"] == "OK" and test["returncode"] == 0, f"failed or skipped {test['name']}")
        # Meson prefixes the name with the suite and project.
        passed.append(test["name"].rsplit(":", 1)[-1].rsplit(" / ", 1)[-1])
    require(sorted(names) == sorted(passed) and len(set(passed)) == len(names),
            "native test results differ from the Android test plan")
    return sorted(passed)


def native_suite(sdk, lib):
    base = "android-" + uuid.uuid4().hex
    # Meson edits DT_RUNPATH during installation. Push the exact libraries
    # that the independent SDK consumer linked and whose hashes we report.
    hashes = {p.name: digest(p) for p in sorted(lib.glob("lib*.so"))}
    env = dict(os.environ, OPTICS_ANDROID_TEST_LIBDIR=str(lib))
    passed = []
    for tree in (sdk.parent / "optics-check-sdk", sdk):
        subprocess.run(["meson", "test", "-C", tree, "--suite", "android", "--no-rebuild",
                        "--logbase", base, "--print-errorlogs"],
                       env=env, cwd=ROOT, check=True, timeout=1200)
        plan = json.loads((tree / "meson-info/intro-tests.json").read_bytes())
        # Keep raw Meson logs private. They can contain runner environment.
        with (tree / "meson-logs" / (base + ".json")).open(encoding="utf-8") as records:
            passed.extend(native_results(plan, map(json.loads, records)))
    require(len(set(passed)) == len(passed), "duplicate native test names across projects")
    return {"passed": sorted(passed), "libraries": hashes}


def check_run(report, profile, release, apk, args):
    require(report["apk_sha256"] == digest(apk), "wrong APK exercised")
    evidence.check_evidence(report, profile, release, args)


def exercise(apk, profile, release, args):
    options = ["--cycles", str(args.cycles), "--keyboard", "--pixels", "--process-restart"]
    duration = 0
    if not release:
        options.append("--require-validation")
        if profile == "ui":
            options.append("--services")
            duration = args.soak_seconds
    elif profile == "ui" and args.frame_times:
        options.append("--frame-times")
        duration = getattr(args, "release_seconds", 0)
    if duration:
        options.extend(["--soak-seconds", str(duration)])
    print(f"Testing {profile} ({'release' if release else 'validation'})", flush=True)
    run(ADB, "install", "-r", apk, timeout=120)
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "smoke.json"
        try:
            script("smoke.py", "--apk", apk, "--report", path, *options,
                   timeout=180 + 45 * args.cycles + duration)
        finally:
            # Confine cleanup to this test package, including on a failed assertion.
            shell("am", "force-stop", PACKAGE)
        report = json.loads(path.read_bytes())
    check_run(report, profile, release, apk, args)
    return report


def build_packages(root, layer):
    tools = Path(os.environ["ANDROID_HOME"]) / "build-tools/36.0.0"
    packages = {}
    for release in (False, True):
        for profile in ("canvas", "ui"):
            options = ["--canvas"] if profile == "canvas" else []
            options += ["--release"] if release else ["--validation-layer", layer]
            script("build.py", root, *options, timeout=1200)
            unsigned = None
            if release:
                unsigned = root / "release" / profile / "portico-unsigned.apk"
                apk = root / "tested" / profile / "portico-test-signed.apk"
                apk.parent.mkdir(parents=True, exist_ok=True)
                sign_debug(tools, root / "debug.keystore", unsigned, apk)
                run(tools / "apksigner", "verify", apk, timeout=60)
                run(tools / "zipalign", "-c", "-P", "16", "4", apk, timeout=30)
            else:
                apk = root / profile / "portico.apk"
            packages[profile, release] = apk, unsigned
    return packages


def exercise_device(sdk, lib, packages, args):
    native = native_suite(sdk, lib)
    runs = {}
    hardware = None
    for (profile, release), (apk, unsigned) in packages.items():
        report = exercise(apk, profile, release, args)
        identity = (report["model"], report["sdk"], report["page_size"],
                    report["gpu"].replace("validation=off", "validation=on"))
        if hardware is None:
            hardware = identity
        require(identity == hardware, "device, OS or driver changed during qualification")
        if release:
            report["unsigned_sha256"] = digest(unsigned)
        runs[profile + ("_release" if release else "_validation")] = report
    return {"native": native, "runs": runs}


def qualify(args):
    pin_device()
    source = revision()
    if args.require_clean:
        require(not source["dirty"], "the runner must start from a clean checkout")
    root = args.output.resolve()
    layer = args.validation_layer.resolve(strict=True)
    packages = build_packages(root, layer)
    sdk = build_sdk(root)
    with staged_sdk(sdk) as lib:
        result = exercise_device(sdk, lib, packages, args)
    require(revision() == source, "source checkout changed during qualification")
    return {"schema": 1, "completed_utc": datetime.now(timezone.utc).isoformat(), "source": source,
            "cycles_per_variant": args.cycles, "soak_seconds": args.soak_seconds,
            "layer_sha256": digest(layer), **result}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Android build root, including the local test key")
    parser.add_argument("--validation-layer", required=True, type=Path)
    parser.add_argument("--report", type=Path, required=True, help="new JSON file for a complete run")
    parser.add_argument("--cycles", type=int, default=10, help="cycles per variant (2 to 100)")
    parser.add_argument("--soak-seconds", type=int, default=60, help="validation UI animation sample")
    parser.add_argument("--frame-times", action="store_true", help="require release UI frame history")
    parser.add_argument("--require-clean", action="store_true", help="require a clean Git checkout")
    args = parser.parse_args()
    if not os.environ.get("ANDROID_HOME"):
        parser.error("set ANDROID_HOME")
    if not 2 <= args.cycles <= 100 or not 5 <= args.soak_seconds <= 3600:
        parser.error("use 2 to 100 cycles and 5 to 3600 seconds")
    if args.report.exists():
        parser.error("choose a new report file for each run")
    args.report.parent.mkdir(parents=True, exist_ok=True)
    result = qualify(args)
    with args.report.open("x", encoding="utf-8") as output:
        json.dump(result, output, indent=2)
        output.write("\n")
    print(f"Device qualification complete: {args.report}")


if __name__ == "__main__":
    main()
