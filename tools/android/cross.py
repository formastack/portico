#!/usr/bin/env python3
"""Generate a platform-only arm64-v8a Meson cross file for Android 13+."""

import argparse
import os
from pathlib import Path
import sys

NDK_VERSION = "29.0.14206865"


def machine_file(sdk=None, ndk=None):
    host = {"linux": "linux-x86_64", "darwin": "darwin-x86_64", "win32": "windows-x86_64"}
    if sys.platform not in host:
        sys.exit(f"Unsupported NDK host {sys.platform}")
    ndk = ndk or os.getenv("ANDROID_NDK_HOME") or os.getenv("NDK_HOME")
    if not ndk:
        if not sdk:
            sys.exit("Set ANDROID_HOME or ANDROID_NDK_HOME")
        ndk = Path(sdk) / "ndk" / NDK_VERSION
    ndk = Path(ndk).resolve()
    if any(c in ndk.as_posix() for c in "'\r\n"):
        sys.exit("Invalid NDK path for a Meson machine file")
    tools = ndk / "toolchains/llvm/prebuilt" / host[sys.platform]
    suffix = ".exe" if sys.platform == "win32" else ""
    if not (tools / "bin" / ("clang" + suffix)).is_file():
        sys.exit(f"Missing NDK toolchain at {tools}")
    return f"""[constants]
tools = '{tools.as_posix()}'
bin = tools / 'bin'

[binaries]
c = [bin / 'clang{suffix}', '--target=aarch64-linux-android33']
ar = bin / 'llvm-ar{suffix}'
strip = bin / 'llvm-strip{suffix}'
pkg-config = 'pkg-config'

[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'

[properties]
android_ndk = '{ndk.as_posix()}'
needs_exe_wrapper = true
pkg_config_libdir = tools / 'sysroot/usr/lib/aarch64-linux-android/33/pkgconfig'

[built-in options]
default_library = 'shared'
libdir = 'lib'
"""


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=os.getenv("ANDROID_HOME") or os.getenv("ANDROID_SDK_ROOT"))
    parser.add_argument("--ndk", type=Path)
    args = parser.parse_args()
    print(machine_file(args.sdk, args.ndk), end="")
