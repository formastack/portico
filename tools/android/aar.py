#!/usr/bin/env python3
"""Package the reusable Portico Java host and consumer rules without an application."""

import argparse
from io import BytesIO
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

HOST = Path(__file__).resolve().parents[2] / "libs/window/android"
MANIFEST = b"""<manifest xmlns:android="http://schemas.android.com/apk/res/android"
    package="org.portico.window">
    <uses-sdk android:minSdkVersion="33" />
</manifest>
"""


def sdk_argument(parser):
    parser.add_argument("--sdk", type=Path, default=os.getenv("ANDROID_HOME") or os.getenv("ANDROID_SDK_ROOT"))


def platform_jar(parser, sdk):
    if not sdk:
        parser.error("set ANDROID_HOME or pass --sdk")
    jar = sdk.resolve() / "platforms/android-36/android.jar"
    if not jar.is_file():
        parser.error(f"install platforms;android-36 in {sdk}")
    return jar


def compile_host(classes, jar, tests=()):
    """Compile the same host for library consumers and for the example APK."""
    sources = sorted((HOST / "java/org/portico/window").glob("*.java"))
    if not sources:
        raise SystemExit("PorticoActivity sources missing")
    classes.mkdir()
    subprocess.run(["javac", "--release", "17", "-encoding", "UTF-8", "-classpath", jar,
                    "-d", classes, *sources, *tests], check=True, timeout=120)
    return sorted(classes.rglob("*.class"))


def build_aar(out, jar):
    out.mkdir(parents=True, exist_ok=True)
    target = out / "portico-window.aar"
    with tempfile.TemporaryDirectory(dir=out) as directory:
        stage = Path(directory)
        classes = stage / "classes"
        compiled = compile_host(classes, jar)
        # Explicit ZipInfo keeps both archives independent of the build time.
        data = BytesIO()
        with zipfile.ZipFile(data, "w") as library:
            for path in compiled:
                name = path.relative_to(classes).as_posix()
                library.writestr(zipfile.ZipInfo(name), path.read_bytes())
        archive = stage / target.name
        with zipfile.ZipFile(archive, "w") as aar:
            aar.writestr(zipfile.ZipInfo("AndroidManifest.xml"), MANIFEST)
            aar.writestr(zipfile.ZipInfo("classes.jar"), data.getvalue())
            aar.writestr(zipfile.ZipInfo("proguard.txt"), (HOST / "consumer-rules.pro").read_bytes())
        archive.replace(target)
    return target


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="directory for portico-window.aar")
    sdk_argument(parser)
    args = parser.parse_args()
    print(build_aar(args.output.resolve(), platform_jar(parser, args.sdk)))
