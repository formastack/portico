#!/usr/bin/env python3
"""Check the installed API 33 SDK and optionally run its native tests on one device."""

import argparse
from datetime import datetime, timezone
import hashlib
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import uuid

from build import OPTICS, ROOT, build_projects
from device import device_info, pin_device
from verify import (ACCESSIBILITY, ACTIVITY, EDITOR, api33_libdir, output, require,
                    verify_elf, verify_imports)

PLATFORM = {"window": (), "audio": (), "gamepad": ()}
MODULES = {**PLATFORM, "gfx": (), "text": ("gfx",), "render": ("window", "gfx"),
           "ui": ("gfx", "text"), "app": ("window", "render", "ui", "text", "gfx")}


def library(module):
    return ("optics_" if module in {"gfx", "text"} else "portico_") + module


def sdk_trees(build, platform_only):
    if not platform_only:
        yield OPTICS, build.parent / "optics-check-sdk"
    yield ROOT, build


def build_sdk(root, platform_only=False):
    sdk = os.getenv("ANDROID_HOME") or os.getenv("ANDROID_SDK_ROOT")
    if not sdk:
        sys.exit("set ANDROID_HOME")
    build = build_projects(root, Path(sdk), "check-platform" if platform_only else "check-sdk",
                           release=True, tests=True, platform_only=platform_only)
    for src, tree in sdk_trees(build, platform_only):
        subprocess.run([sys.executable, "-B", src / "tests/project/test_install_plan.py", tree],
                       check=True, timeout=60, cwd=src)
    return build


def check_framework(directory):
    # The installed files are the consumer's only source for the Activity,
    # Java services and the rules preserving names looked up through JNI.
    source = Path(__file__).resolve().parents[2] / "libs/window/android"
    files = [Path("consumer-rules.pro")]
    for name in (ACTIVITY, EDITOR, ACCESSIBILITY):
        files.append(Path("java", *name.split(".")).with_suffix(".java"))
    for path in files:
        installed = directory / path
        require(installed.is_file() and installed.resolve().is_relative_to(directory.resolve())
                and installed.stat().st_size and installed.read_bytes() == (source / path).read_bytes(),
                f"missing or stale SDK file {path}")
    require(not list(directory.rglob("PorticoChecks*")), "instrumentation in shared SDK")


def check_flags(flags, lib, modules=MODULES):
    # A stray -I/-L or an absolute object can make the consumer link against
    # the developer's checkout even with PKG_CONFIG_LIBDIR set correctly.
    required = {f"-I{lib.parent / 'include'}", f"-L{lib}", *(f"-l{library(m)}" for m in modules)}
    require(required.issubset(flags), f"incomplete SDK flags: {sorted(required.difference(flags))}")
    for flag in flags:
        require(flag in required or flag in ("-lm", "-pthread")
                or ("gfx" in modules and flag == "-lvulkan")
                or flag.startswith(("-DOPTICS_", "-DPORTICO_")), f"non-SDK consumer flag {flag}")


@contextmanager
def staged_sdk(build, platform_only=False):
    modules = PLATFORM if platform_only else MODULES
    info = json.loads((build / "meson-info/intro-compilers.json").read_bytes())
    compiler = info["host"]["c"]["exelist"]
    tools = Path(compiler[0]).parent
    platform = api33_libdir(tools)
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        for _, tree in sdk_trees(build, platform_only):
            subprocess.run(["meson", "install", "-C", tree, "--skip-subprojects", "--no-rebuild",
                            "--destdir", stage], check=True, timeout=60)
        metadata, = stage.rglob("portico.pc")
        lib = metadata.parent.parent
        check_framework(lib.parent / "share/portico/android")
        names = {f"lib{library(m)}.so" for m in modules}
        require({p.name for p in lib.glob("*.so*")} == names, "incomplete or unexpected shared SDK")
        dependencies = {}
        for module, deps in modules.items():
            name = f"lib{library(module)}.so"
            require((lib / name).resolve().parent == lib.resolve(), f"unpackaged SDK file {name}")
            report = output(tools / "llvm-readelf", "-h", "-lW", "-d", "-n", lib / name)
            dependencies[name] = verify_elf(report, name, platform, {f"lib{library(dep)}.so" for dep in deps})
            require(not re.search(r"\((?:RUNPATH|RPATH)\)", report), f"runtime search path in {name}")
        verify_imports(tools, lib, dependencies)
        if not platform_only:
            exports = output(tools / "llvm-nm", "-D", "--defined-only", lib / "liboptics_text.so")
            require(not re.search(r"^\S+\s+\w\s+(?:FT_|hb_|fribidi_)", exports, re.M),
                    "private font symbols exported by liboptics_text.so")
        # Exclude build tree, system .pc files and compiler search overrides.
        env = {k: v for k, v in os.environ.items() if not k.startswith("PKG_CONFIG_")
               and k not in ("CPATH", "C_INCLUDE_PATH", "LIBRARY_PATH")}
        env["PKG_CONFIG_LIBDIR"] = str(metadata.parent)
        flags = shlex.split(subprocess.check_output(
            ["pkg-config", "--define-prefix", "--cflags", "--libs", "portico"],
            text=True, env=env, timeout=10))
        check_flags(flags, lib, modules)
        source = stage / "consumer.c"
        source.write_text("""
#include <portico/portico.h>
#include <portico/window/android.h>
int main(void) {
    int major, minor, patch;
    portico_window_android_bind(nullptr);
    if (portico_window_android_set_back_as_escape(false))
        return 1;
""" + "".join(f"    {library(m)}_version(&major, &minor, &patch);\n" for m in modules) +
                          "    return major;\n}\n", encoding="utf-8")
        subprocess.run([tools / "clang", "--target=aarch64-linux-android33", "-std=c23", "-Werror",
                        "-Wl,--no-undefined", source, *flags, "-o", stage / "consumer"],
                       check=True, env=env, timeout=30)
        yield lib


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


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


def native_suite(sdk, lib, platform_only=False):
    base = "android-" + uuid.uuid4().hex
    # Meson edits DT_RUNPATH during installation. Push the exact libraries
    # that the independent SDK consumer linked and whose hashes we report.
    hashes = {p.name: digest(p) for p in sorted(lib.glob("lib*.so"))}
    env = dict(os.environ, OPTICS_ANDROID_TEST_LIBDIR=str(lib))
    passed = []
    for _, tree in sdk_trees(sdk, platform_only):
        subprocess.run(["meson", "test", "-C", tree, "--suite", "android", "--no-rebuild",
                        "--logbase", base, "--print-errorlogs"],
                       env=env, cwd=ROOT, check=True, timeout=1200)
        plan = json.loads((tree / "meson-info/intro-tests.json").read_bytes())
        # Keep raw Meson logs private. They can contain runner environment.
        with (tree / "meson-logs" / (base + ".json")).open(encoding="utf-8") as records:
            passed.extend(native_results(plan, map(json.loads, records)))
    require(len(set(passed)) == len(passed), "duplicate native test names across projects")
    return {"passed": sorted(passed), "libraries": hashes}


def rust_result(name, stdout):
    summaries = re.findall(r"^test result: (.*)$", stdout, re.M)
    require(len(summaries) == 1, f"expected a single Rust test result in {name}")
    counts = re.fullmatch(r"ok\. (\d+) passed; 0 failed; 0 ignored; 0 measured; 0 filtered out(?:; .*)?",
                          summaries[0])
    require(counts, f"failed, ignored or filtered Rust tests in {name}: {summaries[0]}")
    passed = int(counts[1])
    require(passed, f"no successful Rust tests in {name}")
    return {"passed": passed, "ignored": 0}


def rust_suite(binaries, lib):
    """Use the same staging, timeout and cleanup as the C tests, with no APK."""
    results = {}
    runner = ROOT / "tests/android/run.py"
    env = dict(os.environ, OPTICS_ANDROID_TEST_LIBDIR=str(lib))
    libraries = sorted(lib.glob("lib*.so"))
    with tempfile.TemporaryDirectory() as tmp:
        test = Path(tmp) / "test_rust"
        for name, binary in sorted(binaries.items()):
            print(f"Running {name}", flush=True)
            shutil.copyfile(binary, test)
            result = subprocess.run([sys.executable, "-B", runner, test, *libraries],
                                    env=env, text=True, stdout=subprocess.PIPE, timeout=140)
            if result.returncode:
                print(result.stdout, file=sys.stderr)
                result.check_returncode()
            results[name] = rust_result(name, result.stdout)
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Android build root")
    parser.add_argument("--build", action="store_true", help="rebuild the selected SDK before verification")
    parser.add_argument("--platform-only", action="store_true", help="verify window, audio and gamepad without Optics")
    parser.add_argument("--rust-tests", action="store_true",
                        help="cross-compile Rust tests and include them in an optional device run")
    parser.add_argument("--device-report", type=Path, metavar="FILE",
                        help="build and test staged native libraries on one ADB device without installing an APK")
    args = parser.parse_args()
    if args.device_report:
        if args.device_report.exists():
            parser.error("choose a new report file for each run")
        pin_device()
        target = device_info()
        args.device_report.parent.mkdir(parents=True, exist_ok=True)
    root = args.output.resolve()
    build = root / ("check-platform" if args.platform_only else "check-sdk")
    if args.build or args.device_report:
        build = build_sdk(root, args.platform_only)
    if args.rust_tests:
        from check_rust import test_binaries
        modules = PLATFORM if args.platform_only else MODULES
        binaries = test_binaries(build, args.platform_only, {f"lib{library(m)}.so" for m in modules})
        print(f"Verified {len(binaries)} Rust test executables")
    with staged_sdk(build, args.platform_only) as installed:
        print(f"Verified SDK in {installed}")
        if not args.device_report:
            return
        native = native_suite(build, installed, args.platform_only)
        if args.rust_tests:
            native["rust"] = rust_suite(binaries, installed)
    require(device_info() == target, "device changed during the native suite")
    report = {"schema": "portico-android-native-v1",
              "profile": "platform" if args.platform_only else "paired",
              "device": target, "native": native,
              "completed_utc": datetime.now(timezone.utc).isoformat()}
    with args.device_report.open("x", encoding="utf-8") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    print(f"Native SDK checks passed: {args.device_report}")


if __name__ == "__main__":
    main()
