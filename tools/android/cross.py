#!/usr/bin/env python3
"""Generate a platform-only arm64-v8a Meson cross file for Android 13+."""

import argparse
import os
from pathlib import Path
import subprocess
import sys

NDK_VERSION = "29.0.14206865"
TARGET = "aarch64-linux-android33"


def ndk_candidates(sdk, ndk):
    if ndk is not None:
        yield Path(ndk)
        return
    for key in ("NDK_HOME", "ANDROID_NDK_HOME"):
        if os.getenv(key):
            yield Path(os.environ[key])
    if sdk:
        yield Path(sdk) / "ndk" / NDK_VERSION


def check_ndk(ndk, tools, suffix):
    for name in ("clang", "llvm-ar", "llvm-strip"):
        if not (tools / "bin" / (name + suffix)).is_file():
            return f"missing {name}"
    if not (ndk / "sources/android/native_app_glue/android_native_app_glue.c").is_file():
        return "missing NativeActivity glue"
    if not (tools / "sysroot/usr/lib/aarch64-linux-android/33/libandroid.so").is_file():
        return "missing arm64 Android API 33 libraries"
    # The platform uses constexpr but does not need graphics' #embed or Vulkan.
    result = subprocess.run(
        [tools / "bin" / ("clang" + suffix), f"--target={TARGET}", "-std=c23",
         "-x", "c", "-fsyntax-only", "-"],
        input=b"constexpr bool supported = true; static_assert(supported);\n",
        capture_output=True, timeout=15)
    if result.returncode:
        return "compiler lacks C23 constexpr"
    return None


def machine_file(sdk=None, ndk=None):
    host = {"linux": "linux-x86_64", "darwin": "darwin-x86_64", "win32": "windows-x86_64"}
    if sys.platform not in host:
        sys.exit(f"Unsupported NDK host {sys.platform}")
    suffix = ".exe" if sys.platform == "win32" else ""
    for candidate in dict.fromkeys(ndk_candidates(sdk, ndk)):
        ndk = candidate.expanduser().resolve()
        if any(c in ndk.as_posix() for c in "'\r\n"):
            sys.exit("Invalid NDK path for a Meson machine file")
        tools = ndk / "toolchains/llvm/prebuilt" / host[sys.platform]
        try:
            error = check_ndk(ndk, tools, suffix)
        except (OSError, subprocess.TimeoutExpired) as exc:
            error = str(exc)
        if not error:
            break
        print(f"Skipping {ndk}: {error}", file=sys.stderr)
    else:
        sys.exit(f"Install ndk;{NDK_VERSION} or pass --ndk pointing to a C23 NDK")
    print(f"Android NDK: {ndk}", file=sys.stderr)
    return f"""[constants]
tools = '{tools.as_posix()}'
bin = tools / 'bin'

[binaries]
c = [bin / 'clang{suffix}', '--target={TARGET}']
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
