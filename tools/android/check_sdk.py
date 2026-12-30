#!/usr/bin/env python3
"""Link an API 33 consumer using only the installed five-library Android SDK."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

from build import build_projects
from optics_lab import ROOT, OPTICS, evidence
from verify import (ACCESSIBILITY, ACTIVITY, EDITOR, api33_libdir, output, require,
                    verify_elf, verify_imports)

MODULES = evidence.MODULES
library = evidence.library


def build_sdk(root):
    sdk = os.getenv("ANDROID_HOME") or os.getenv("ANDROID_SDK_ROOT")
    if not sdk:
        sys.exit("set ANDROID_HOME")
    build = build_projects(root, Path(sdk), "check-sdk", release=True, tests=True)
    for src, tree in ((OPTICS, root / "optics-check-sdk"), (ROOT, build)):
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


def check_flags(flags, lib):
    # A stray -I/-L or an absolute object can make the consumer link against
    # the developer's checkout even with PKG_CONFIG_LIBDIR set correctly.
    required = {f"-I{lib.parent / 'include'}", f"-L{lib}", *(f"-l{library(m)}" for m in MODULES)}
    require(required.issubset(flags), f"incomplete SDK flags: {sorted(required.difference(flags))}")
    for flag in flags:
        require(flag in required or flag in ("-lm", "-pthread", "-lvulkan")
                or flag.startswith(("-DOPTICS_", "-DPORTICO_")), f"non-SDK consumer flag {flag}")


@contextmanager
def staged_sdk(build):
    info = json.loads((build / "meson-info/intro-compilers.json").read_bytes())
    compiler = info["host"]["c"]["exelist"]
    tools = Path(compiler[0]).parent
    platform = api33_libdir(tools)
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        for tree in (build.parent / "optics-check-sdk", build):
            subprocess.run(["meson", "install", "-C", tree, "--skip-subprojects", "--no-rebuild",
                            "--destdir", stage], check=True, timeout=60)
        metadata, = stage.rglob("portico.pc")
        lib = metadata.parent.parent
        check_framework(lib.parent / "share/portico/android")
        names = {f"lib{library(m)}.so" for m in MODULES}
        require({p.name for p in lib.glob("*.so*")} == names, "incomplete or unexpected shared SDK")
        dependencies = {}
        for module, deps in MODULES.items():
            name = f"lib{library(module)}.so"
            require((lib / name).resolve().parent == lib.resolve(), f"unpackaged SDK file {name}")
            report = output(tools / "llvm-readelf", "-h", "-lW", "-d", "-n", lib / name)
            dependencies[name] = verify_elf(report, name, platform, {f"lib{library(dep)}.so" for dep in deps})
            require(not re.search(r"\((?:RUNPATH|RPATH)\)", report), f"runtime search path in {name}")
        verify_imports(tools, lib, dependencies)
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
        check_flags(flags, lib)
        source = stage / "consumer.c"
        source.write_text("""
#include <portico/portico.h>
#include <portico/window/android.h>
int main(void) {
    int major, minor, patch;
    optics_gfx_version(&major, &minor, &patch);
    portico_ui_version(&major, &minor, &patch);
    optics_text_version(&major, &minor, &patch);
    portico_window_android_bind(nullptr);
    return portico_app_run(nullptr);
}
""", encoding="utf-8")
        subprocess.run([tools / "clang", "--target=aarch64-linux-android33", "-std=c23", "-Werror",
                        "-Wl,--no-undefined", source, *flags, "-o", stage / "consumer"],
                       check=True, env=env, timeout=30)
        yield lib


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Android output root containing both SDK builds")
    parser.add_argument("--build", action="store_true", help="rebuild both SDKs before verification")
    args = parser.parse_args()
    root = args.output.resolve()
    with staged_sdk(build_sdk(root) if args.build else root / "check-sdk") as installed:
        print(f"Verified SDK in {installed}")
