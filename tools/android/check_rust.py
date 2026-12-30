#!/usr/bin/env python3
"""Build and check the Portico Rust NativeActivity example using the UI APK toolchain."""

import argparse
import json
import os
from pathlib import Path
import subprocess

from optics_lab import ROOT
from verify import api33_libdir, output, require, verify_elf, verify_exports, verify_imports

TARGET = "aarch64-linux-android"
LIBRARY = "libportico_mobile.so"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Android output root created by tools/android/build.py")
    args = parser.parse_args()
    root = args.output.resolve()
    compiler = root / "ui/meson-info/intro-compilers.json"
    if not compiler.is_file():
        parser.error("build the UI demo before compiling the Rust example")
    tools = Path(json.loads(compiler.read_bytes())["host"]["c"]["exelist"][0]).parent
    clang = tools / (TARGET + "33-clang")
    target = root / "cargo"
    env = dict(os.environ,
               ANDROID_NDK_HOME=str(tools.parents[4]),
               CC_aarch64_linux_android=str(clang),
               AR_aarch64_linux_android=str(tools / "llvm-ar"),
               CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER=str(clang),
               BINDGEN_EXTRA_CLANG_ARGS_aarch64_linux_android=(
                   f'--target={TARGET}33 --sysroot="{tools.parent / "sysroot"}"'),
               OPTICS_BUILD_DIR=str(root / "optics-ui"),
               PORTICO_BUILD_DIR=str(root / "ui"),
               OPTICS_STATIC="1", OPTICS_DYNAMIC="0", PKG_CONFIG_ALLOW_CROSS="1")
    subprocess.run(["cargo", "rustc", "--locked", "--target", TARGET, "--target-dir", target,
                    "-p", "portico-android", "--example", "portico_mobile", "--",
                    "-C", "link-arg=-Wl,-soname," + LIBRARY],
                   cwd=ROOT, env=env, check=True, timeout=900)
    lib = target / TARGET / "debug/examples" / LIBRARY
    report = output(tools / "llvm-readelf", "-h", "-lW", "-d", "-n", lib)
    deps = verify_elf(report, LIBRARY, api33_libdir(tools))
    require("libvulkan.so" in deps and "libandroid.so" in deps, "missing native Portico bindings")
    verify_imports(tools, lib.parent, {LIBRARY: deps})
    symbols = output(tools / "llvm-nm", "-D", "--defined-only", lib)
    verify_exports(symbols, checks=False)
    print(f"Verified Rust NativeActivity in {lib}")


if __name__ == "__main__":
    main()
