"""ADB selection and read-only device facts shared by the Android runners."""

import os
from pathlib import Path
import subprocess

SDK = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
ADB = Path(SDK) / "platform-tools/adb" if SDK else "adb"


def pin_device():
    # Never redirect later input to another phone after a USB disconnect.
    serial = subprocess.check_output([ADB, "get-serialno"], text=True, timeout=10).strip()
    if not serial or serial == "unknown" or len(serial.split()) != 1:
        raise SystemExit("Select one Android device")
    os.environ["ANDROID_SERIAL"] = serial


def shell(*args):
    return subprocess.check_output([ADB, "shell", *args], timeout=15, text=True).strip()


def device_info(query=shell):
    return {"model": query("getprop", "ro.product.model"),
            "sdk": int(query("getprop", "ro.build.version.sdk")),
            "page_size": int(query("getconf", "PAGE_SIZE"))}
