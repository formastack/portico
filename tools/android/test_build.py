"""Negative packaging tests. Also runnable on a host without an Android SDK."""

from io import BytesIO
import json
import os
from pathlib import Path, PurePosixPath, PureWindowsPath
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET
import zipfile

from aar import HOST, build_aar
from build import ANDROID, write_manifest
import check_rust
import check_sdk
from check_sdk import PLATFORM, check_flags, check_framework
from cross import NDK_VERSION, machine_file
from verify import (ACTIVITY, CHECKS, DEMO, LAYER, NATIVE_ACTIVITY, PACKAGE, api33_libdir, output,
                    verify_apk, verify_dex, verify_elf, verify_entries, verify_exports, verify_imports,
                    verify_layer, verify_manifest)


class PlatformToolchain(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.sdk = Path(tmp.name).resolve()
        self.selected = self.sdk / "selected"
        self.inherited = self.sdk / "inherited"
        self.enterContext(patch.dict(os.environ, NDK_HOME=str(self.selected),
                                     ANDROID_NDK_HOME=str(self.inherited)))

    @patch("cross.check_ndk", return_value=None)
    def test_selected_ndk_precedes_inherited_runner_default(self, check):
        self.assertIn(f"android_ndk = '{self.selected.as_posix()}'", machine_file(self.sdk))
        self.assertEqual(check.call_count, 1)

    @patch("cross.subprocess.run")
    def test_automatic_selection_skips_incompatible_toolchains(self, run):
        bundled = self.sdk / "ndk" / NDK_VERSION
        run.side_effect = [subprocess.CompletedProcess([], 1), subprocess.CompletedProcess([], 0)]
        with patch.object(Path, "is_file", lambda path: self.selected not in path.parents):
            self.assertIn(f"android_ndk = '{bundled.as_posix()}'", machine_file(self.sdk))
        first, second = run.call_args_list
        self.assertIn(self.inherited, first.args[0][0].parents)
        self.assertIn(bundled, second.args[0][0].parents)
        self.assertIn(b"constexpr", run.call_args.kwargs["input"])

    def test_explicit_ndk_never_falls_back(self):
        with patch("cross.check_ndk", return_value="no constexpr") as check:
            with self.assertRaisesRegex(SystemExit, "C23 NDK"):
                machine_file(self.sdk, self.inherited)
        self.assertEqual([call.args[0] for call in check.call_args_list], [self.inherited])


class NativeSdk(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name)
        self.report = self.out / "native.json"
        self.target = {"model": "phone", "sdk": 36, "page_size": 4096}
        self.args = ["check_sdk.py", tmp.name, "--platform-only"]

    @patch("check_sdk.subprocess.run")
    def test_rust_device_tests_require_a_nonempty_successful_run(self, run):
        binary = self.out / "probe"
        binary.write_bytes(b"test")
        for count in (0, 1):
            line = f"test result: ok. {count} passed; 0 failed; 0 ignored; 0 measured; 0 filtered out"
            run.return_value = subprocess.CompletedProcess([], 0, stdout=line)
            if not count:
                with self.assertRaisesRegex(SystemExit, "no successful Rust tests"):
                    check_sdk.rust_suite({"probe": binary}, self.out)
            else:
                self.assertEqual(check_sdk.rust_suite({"probe": binary}, self.out),
                                 {"probe": {"passed": 1, "ignored": 0}})
        run.return_value = subprocess.CompletedProcess([], 1, stdout=line)
        with patch("sys.stderr"), self.assertRaises(subprocess.CalledProcessError):
            check_sdk.rust_suite({"probe": binary}, self.out)

    def test_rust_results_reject_skips_filters_and_duplicate_summaries(self):
        summary = "test result: ok. 1 passed; 0 failed; 0 ignored; 0 measured; 0 filtered out; finished in 0.00s"
        self.assertEqual(check_sdk.rust_result("probe", summary), {"passed": 1, "ignored": 0})
        for output in (summary.replace("0 ignored", "1 ignored"), summary.replace("0 filtered", "1 filtered"),
                       summary + "\n" + summary):
            with self.subTest(output=output), self.assertRaises(SystemExit):
                check_sdk.rust_result("probe", output)

    def test_rust_sdk_selection_ignores_package_overrides(self):
        info = self.out / "meson-info/intro-compilers.json"
        info.parent.mkdir()
        compiler = "/ndk/toolchains/llvm/prebuilt/linux/bin/clang"
        info.write_text(json.dumps({"host": {"c": {"exelist": [compiler]}}}))
        overrides = dict.fromkeys(("OPTICS_GFX_USE_INSTALLED", "OPTICS_PREBUILT_DIR",
                                   "PORTICO_WINDOW_BUILD_DIR", "PORTICO_PREBUILT_DIR", "PORTICO_USE_INSTALLED",
                                   "PKG_CONFIG_ALL_STATIC", "PKG_CONFIG_PATH_aarch64_linux_android",
                                   "TARGET_PKG_CONFIG_PATH", "LIBRARY_PATH"), "unrelated")
        with patch.dict(os.environ, overrides, NDK_HOME="/old", ANDROID_NDK_HOME="/other"):
            _, env = check_rust.rust_toolchain(self.out)
        self.assertFalse(overrides.keys() & env.keys())
        self.assertEqual(env["NDK_HOME"], str(Path("/ndk")))
        self.assertEqual(env["ANDROID_NDK_HOME"], env["NDK_HOME"])
        self.assertEqual(env["PORTICO_BUILD_DIR"], str(self.out))
        self.assertEqual(env["PKG_CONFIG_LIBDIR"], str(self.out / "meson-uninstalled"))
        with patch("build.OPTICS", self.out), self.assertRaisesRegex(SystemExit, "sibling Optics"):
            check_rust.rust_toolchain(self.out, self.out / "optics-check-sdk")

        with patch("build.OPTICS", self.out):
            _, env = check_rust.rust_toolchain(self.out, self.out / "sdk", optics_source=self.out)
            self.assertEqual(env["OPTICS_BUILD_DIR"], str(self.out / "sdk"))

    @patch("check_rust.rust_toolchain", return_value=(Path("/tools"), {}))
    @patch("check_rust.output", return_value="")
    @patch("check_rust.subprocess.check_output")
    def test_rust_test_collection_checks_each_target(self, cargo, readelf, toolchain):
        packages, artifacts = [], []
        for crate in ("portico-platform", "portico-window", "portico-audio", "portico-gamepad", "portico-android"):
            targets = [{"kind": ["lib"], "test": True, "name": crate.replace("-", "_")}]
            if crate == "portico-window":
                targets.append({"kind": ["test"], "test": True, "name": "smoke"})
            packages.append({"name": crate, "id": crate, "targets": targets})
            artifacts.extend(json.dumps({"profile": {"test": True}, "executable": target["name"],
                                         "package_id": crate, "target": target}) for target in targets)
        metadata = json.dumps({"packages": packages})
        libraries = {"libportico_audio.so", "libportico_window.so", "libportico_gamepad.so"}
        readelf.return_value = "\n".join(f"(NEEDED) Shared library: [{name}]" for name in libraries)
        cargo.side_effect = [metadata, "\n".join(artifacts)]
        binaries = check_rust.test_binaries(self.out, True, libraries)
        self.assertIn("portico-window/smoke", binaries)
        self.assertIn("portico-android/portico_android", binaries)
        for invalid in ([a for a in artifacts if "smoke" not in a],
                        [a for a in artifacts if "portico-android" not in a], artifacts + artifacts[:1]):
            cargo.side_effect = [metadata, "\n".join(invalid)]
            with self.assertRaises(SystemExit):
                check_rust.test_binaries(self.out, True, libraries)
        for invalid in ("", readelf.return_value + "\n(NEEDED) Shared library: [liboptics_gfx.so]"):
            readelf.return_value = invalid
            cargo.side_effect = [metadata, "\n".join(artifacts)]
            with self.assertRaisesRegex(SystemExit, "dependency mismatch"):
                check_rust.test_binaries(self.out, True, libraries)

    @patch("check_sdk.staged_sdk")
    @patch("check_sdk.pin_device")
    @patch("check_sdk.native_suite")
    def test_no_device_access_without_explicit_report(self, native, pin, stage):
        with patch("sys.argv", self.args):
            check_sdk.main()
        stage.assert_called_once_with(self.out / "check-platform", True)
        pin.assert_not_called()
        native.assert_not_called()

    @patch("check_sdk.pin_device")
    @patch("check_sdk.device_info")
    @patch("check_sdk.build_sdk")
    @patch("check_sdk.staged_sdk")
    @patch("check_sdk.native_suite")
    def test_native_report_requires_success_on_one_target(self, native, stage, build, device, pin):
        device.return_value = self.target
        build.return_value = self.out / "check-platform"
        stage.return_value.__enter__.return_value = self.out / "staged"
        native.return_value = {"passed": ["sdk_versions"], "libraries": {}}
        with patch("sys.argv", self.args + ["--device-report", str(self.report)]):
            native.side_effect = SystemExit("missing test")
            with self.assertRaisesRegex(SystemExit, "missing test"):
                check_sdk.main()
            self.assertFalse(self.report.exists())
            native.side_effect = None
            device.side_effect = [self.target, dict(self.target, sdk=35)]
            with self.assertRaisesRegex(SystemExit, "device changed"):
                check_sdk.main()
            self.assertFalse(self.report.exists())
            device.side_effect = None
            check_sdk.main()
            native.assert_called_with(build.return_value, self.out / "staged", True)
            saved = json.loads(self.report.read_text())
            self.assertEqual(saved["profile"], "platform")
            self.assertEqual(saved["native"], native.return_value)
            self.assertEqual(saved["device"], self.target)
            self.assertNotIn("runs", saved)
            pin.reset_mock()
            with patch("sys.stderr"), self.assertRaises(SystemExit):
                check_sdk.main()
            pin.assert_not_called()
            self.assertEqual(json.loads(self.report.read_text()), saved)


class AndroidPackaging(unittest.TestCase):
    def test_reusable_host_archive_is_deterministic_and_application_free(self):
        sdk = os.getenv("ANDROID_HOME") or os.getenv("ANDROID_SDK_ROOT")
        jar = Path(sdk or "") / "platforms/android-36/android.jar"
        if not sdk or not jar.is_file() or not shutil.which("javac"):
            self.skipTest("requires JDK 17 and Android SDK platform 36")
        with tempfile.TemporaryDirectory() as tmp:
            first = build_aar(Path(tmp) / "first", jar)
            second = build_aar(Path(tmp) / "second", jar)
            self.assertEqual(first.read_bytes(), second.read_bytes())
            with zipfile.ZipFile(first) as package:
                self.assertEqual(package.namelist(), ["AndroidManifest.xml", "classes.jar", "proguard.txt"])
                manifest = ET.fromstring(package.read("AndroidManifest.xml"))
                self.assertEqual(manifest.attrib, {"package": "org.portico.window"})
                self.assertEqual([e.tag for e in manifest], ["uses-sdk"])
                self.assertEqual(manifest[0].attrib, {ANDROID + "minSdkVersion": "33"})
                self.assertEqual(package.read("proguard.txt"), (HOST / "consumer-rules.pro").read_bytes())
                with zipfile.ZipFile(BytesIO(package.read("classes.jar"))) as classes:
                    names = classes.namelist()
                    for cls in ("PorticoActivity", "PorticoEditor", "PorticoAccessibility"):
                        self.assertIn("org/portico/window/" + cls + ".class", names)
                    for name in names:
                        self.assertTrue(name.startswith("org/portico/window/") and name.endswith(".class"))
                        self.assertNotIn("PorticoChecks", name)
                        self.assertTrue(classes.read(name).startswith(b"\xca\xfe\xba\xbe"))

    def test_release_rejects_layer_before_build(self):
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp) / "build"
            result = subprocess.run([sys.executable, "-B", Path(__file__).with_name("build.py"),
                                     out, "--release", "--validation-layer", "layer.so"],
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 2)
            self.assertIn("--validation-layer", result.stderr)
            self.assertFalse(out.exists())

    def test_manifest_variants(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "AndroidManifest.xml"
            for canvas, checks in ((True, False), (False, True), (False, False)):
                write_manifest(path, canvas, checks)
                manifest = ET.parse(path)
                app = manifest.find("application")
                self.assertNotIn(ANDROID + "debuggable", app.attrib)
                self.assertEqual(app.get(ANDROID + "hasCode"), "false" if canvas else "true")
                self.assertEqual(app.find("activity").get(ANDROID + "name"),
                                 NATIVE_ACTIVITY if canvas else ACTIVITY)
                self.assertEqual([test.attrib for test in manifest.findall("instrumentation")],
                                 [{ANDROID + "name": CHECKS, ANDROID + "targetPackage": PACKAGE}]
                                 if checks else [])

    def test_rust_apps_select_their_own_library_and_only_mobile_needs_vulkan(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "AndroidManifest.xml"
            for example in (check_rust.PLATFORM, check_rust.MOBILE):
                write_manifest(path, False, False, example)
                doc = ET.parse(path)
                self.assertEqual(doc.getroot().get("package"), example.package)
                self.assertEqual(doc.find("application/activity/meta-data").get(ANDROID + "value"), example.module)
                self.assertEqual(doc.find("uses-feature") is not None, example.vulkan)
                self.assertIsNone(doc.find("instrumentation"))
        self.assertNotEqual(check_rust.PLATFORM.package, check_rust.MOBILE.package)

    def test_manifest_requires_launcher_lifecycle_and_its_own_metadata(self):
        badging = f"""package: name='{PACKAGE}' compileSdkVersion='36'
minSdkVersion:'33'
targetSdkVersion:'36'
launchable-activity: name='{ACTIVITY}'
  uses-feature: name='android.hardware.vulkan.version' version='4206592'
"""
        namespace = "http://schemas.android.com/apk/res/android"
        tree = f"""  E: manifest (line=2)
      E: application (line=5)
        A: {namespace}:hasCode(0x0101000c)=true
        A: {namespace}:allowBackup(0x01010280)=false
        A: {namespace}:usesCleartextTraffic(0x010104ec)=false
          E: activity (line=6)
            A: {namespace}:name(0x01010003)="{ACTIVITY}"
            A: {namespace}:exported(0x01010010)=true
            A: {namespace}:launchMode(0x0101001d)=2
            A: {namespace}:configChanges(0x0101001f)=0x00001fb0
              E: meta-data (line=7)
                A: {namespace}:name(0x01010003)="android.app.lib_name"
                A: {namespace}:value(0x01010024)="portico_demo"
"""
        verify_manifest(badging, tree, canvas=False, release=True, checks=False)
        platform = check_rust.PLATFORM
        badging_platform = badging.replace(PACKAGE, platform.package).split("uses-feature:")[0]
        tree_platform = tree.replace("portico_demo", platform.module)
        verify_manifest(badging_platform, tree_platform, False, True, False, platform)
        for bad, wrong in ((badging, tree_platform), (badging_platform, tree),
                           (badging.replace(PACKAGE, platform.package), tree_platform)):
            with self.assertRaises(SystemExit):
                verify_manifest(bad, wrong, False, True, False, platform)
        for old, new in (("0x00001fb0", "0x00001f30"), ("0x01010010)=true", "0x01010010)=false"),
                         ("0x01010280)=false", "0x01010280)=true"),
                         ("              E: meta-data", "          E: meta-data"),
                         (':value(0x01010024)', ':label(0x01010001)')):
            with self.subTest(old=old), self.assertRaises(SystemExit):
                verify_manifest(badging, tree.replace(old, new), False, True, False)
        debug = badging + "application-debuggable\n"
        runner = f"""      E: instrumentation (line=14)
        A: {namespace}:name(0x01010003)="{CHECKS}"
        A: {namespace}:targetPackage(0x01010021)="{PACKAGE}"
"""
        verify_manifest(debug, tree + runner, False, False, True)
        with self.assertRaisesRegex(SystemExit, "instrumentation target"):
            # Both strings are present, but the test targets a different app.
            verify_manifest(debug, tree + runner.replace(PACKAGE, "wrong") +
                            f'      E: other\n        A: {namespace}:targetPackage(0x00)="{PACKAGE}"',
                            False, False, True)

    def test_debug_ui_cannot_opt_out_of_checks(self):
        for canvas, release, layer, checks in ((False, False, False, False),
                                               (False, True, False, True),
                                               (True, False, False, True),
                                               (True, True, True, False)):
            with self.subTest(canvas=canvas, release=release), self.assertRaises(SystemExit):
                verify_apk(None, None, None, canvas=canvas, release=release, layer=layer, checks=checks)

    def test_apk_payload_is_exact_and_mappable(self):
        library = "lib/arm64-v8a/" + DEMO
        canvas = ["AndroidManifest.xml", "resources.arsc", library]
        ui = [*canvas, "classes.dex"]

        def check(files, *, compressed=None, native_only=False, layer=False, misaligned=None, payload=()):
            data = BytesIO()
            with zipfile.ZipFile(data, "w") as package:
                for name in files:
                    info = zipfile.ZipInfo(name)
                    if name.endswith(".so"):
                        alignment = 4096 if name == misaligned else 16384
                        info.extra = bytes(-(data.tell() + 30 + len(name)) % alignment)
                    method = zipfile.ZIP_DEFLATED if name == compressed else zipfile.ZIP_STORED
                    package.writestr(info, b"payload", compress_type=method)
                    info.extra = b""  # zipalign padding occurs only in the local header.
            with zipfile.ZipFile(data) as package:
                verify_entries(package, [DEMO, LAYER] if layer else [DEMO], native_only, payload)

        check(canvas, native_only=True)
        check(ui)
        resources = ["assets/LICENSE", "res/drawable/icon.png"]
        check([*ui, *resources], payload=resources)
        for names in (["classes2.dex"], ["assets/../lib.so"], ["res//icon"], resources * 2):
            with self.subTest(names=names), self.assertRaisesRegex(SystemExit, "invalid app payload"):
                check(ui, payload=names)
        with self.assertRaisesRegex(SystemExit, "entries"):
            check(ui, payload=resources)
        validation = "lib/arm64-v8a/" + LAYER
        check([*ui, validation], layer=True)
        for native in (library, validation):
            with self.subTest(native=native), self.assertRaisesRegex(SystemExit, "16 KiB ZIP"):
                check([*ui, validation], layer=True, misaligned=native)
        for name in (library, "resources.arsc"):
            with self.subTest(name=name), self.assertRaisesRegex(SystemExit, "compressed"):
                check(ui, compressed=name)
        for extra in ("lib/arm64-v8a/" + LAYER, "lib/x86_64/" + DEMO, "classes2.dex", "META-INF/CERT.SF"):
            with self.subTest(extra=extra), self.assertRaisesRegex(SystemExit, "entries"):
                check([*ui, extra])
        with self.assertWarns(UserWarning), self.assertRaisesRegex(SystemExit, "entries"):
            check([*ui, "classes.dex"])
        with self.assertRaisesRegex(SystemExit, "entries"):
            check(canvas)
        with self.assertRaisesRegex(SystemExit, "entries"):
            check(ui, native_only=True)

    def test_ui_dex_requires_services_and_isolates_instrumentation(self):
        def dex_class(name, base, *members):
            header = f"""Class descriptor  : 'Lorg/portico/window/{name};'
  Access flags      : 0x0001 (PUBLIC)
  Superclass        : 'L{base};'
"""
            return header + "".join(f"""      name          : '{field}'
      type          : '{signature}'
      access        : {flags}
""" for field, signature, flags in members)

        ui = (dex_class("PorticoActivity", "android/app/NativeActivity",
                        ("nativeBack", "(J)V", "0x010a"), ("updateBack", "(J)V", "0x0010"),
                        ("updateImmersive", "(Z)V", "0x0010"),
                        ("porticoEditor", "Lorg/portico/window/PorticoEditor;", "0x0010"),
                        ("porticoAccessibility", "Lorg/portico/window/PorticoAccessibility;", "0x0010")) +
              dex_class("PorticoEditor", "java/lang/Object",
                        ("nativeEdit", "(JIII[B[BIIII)Z", "0x010a"),
                        ("update", "(JI[BIIIZZZIII)V", "0x0000")) +
              dex_class("PorticoAccessibility", "android/view/accessibility/AccessibilityNodeProvider",
                        ("connect", "(J)V", "0x0002"), ("publish", "(J[B)V", "0x0002"),
                        ("request", "(JJI)Z", "0x0102")))
        instrumentation = dex_class("PorticoChecks", "android/app/Instrumentation",
                                    ("inject", "(Z)V", "0x010a"), ("presented", "(II)Z", "0x010a"))
        verify_dex(ui, checks=False)
        verify_dex(ui + instrumentation, checks=True)
        for name in ("PorticoEditor", "PorticoAccessibility"):
            with self.subTest(name=name), self.assertRaisesRegex(SystemExit, name):
                verify_dex(ui.replace(name, name + "$Nested"), checks=False)
        for old, new in (("nativeBack", "removed"), ("updateBack", "removed"),
                         ("updateImmersive", "removed"),
                         ("porticoEditor", "removed"), ("(JIII[B[BIIII)Z", "(JII[B[BIIII)Z"),
                         ("0x010a", "0x0102"), ("(J[B)V", "(J)V"), ("(JJI)Z", "(JJI)V"),
                         ("(II)Z", "(II)V"), ("(Z)V", "(I)V")):
            with self.subTest(old=old), self.assertRaisesRegex(SystemExit, "incorrect"):
                verify_dex((ui + instrumentation).replace(old, new), checks=True)
        with self.assertRaisesRegex(SystemExit, "PorticoChecks"):
            verify_dex(ui + instrumentation, checks=False)
        with self.assertRaisesRegex(SystemExit, "PorticoChecks"):
            verify_dex(ui, checks=True)

    def test_sdk_requires_installed_framework_and_shrinker_rules(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(__file__).resolve().parents[2] / "libs/window/android"
            directory = Path(temp) / "android"
            shutil.copytree(source, directory)
            check_framework(directory)
            for path in (directory / "consumer-rules.pro", *directory.rglob("*.java")):
                with self.subTest(file=path.name), self.assertRaisesRegex(SystemExit, path.name):
                    path.write_text("stale", encoding="utf-8")
                    check_framework(directory)
                shutil.copyfile(source / path.relative_to(directory), path)

    def test_sdk_consumer_cannot_fall_back_to_build_tree(self):
        for lib in (PurePosixPath("/sdk/lib"), PureWindowsPath("C:/sdk/lib")):
            flags = [f"-I{lib.parent / 'include'}", f"-L{lib}", "-loptics_gfx", "-loptics_text",
                     "-lportico_window", "-lportico_audio", "-lportico_gamepad",
                     "-lportico_render", "-lportico_app", "-lportico_ui"]
            platform = flags[:2] + flags[4:7]
            check_flags(platform, lib, PLATFORM)
            for extra in ("-loptics_gfx", "-lportico_render", "-lvulkan"):
                with self.subTest(lib=lib, extra=extra), self.assertRaises(SystemExit):
                    check_flags([extra, *platform], lib, PLATFORM)
            check_flags(flags, lib)
            for extra in ("-I/build", "-L/build", "-lfreetype", "/tmp/liboptics.so"):
                with self.subTest(lib=lib, extra=extra), self.assertRaises(SystemExit):
                    check_flags([extra, *flags], lib)
            with self.subTest(lib=lib), self.assertRaises(SystemExit):
                check_flags(flags[:-1], lib)

    def test_validation_layer_cannot_be_an_arbitrary_native_library(self):
        exports = """0001 T vkGetInstanceProcAddr
0002 T vkGetDeviceProcAddr
0003 T vkEnumerateInstanceLayerProperties
"""
        name = b"VK_LAYER_KHRONOS_validation\0"
        verify_layer(exports, name)
        with self.assertRaisesRegex(SystemExit, "layer name"):
            verify_layer(exports, b"VK_LAYER_other\0")
        with self.assertRaisesRegex(SystemExit, "vkGetDeviceProcAddr"):
            verify_layer(exports.replace("vkGetDeviceProcAddr", "removed"), name)

    def test_recovery_exports_are_only_in_instrumented_apks(self):
        entry = "00001000 T ANativeActivity_onCreate\n"
        inject = "00002000 T Java_org_portico_window_PorticoChecks_inject\n"
        presented = "00003000 T Java_org_portico_window_PorticoChecks_presented\n"
        verify_exports(entry, checks=False)
        verify_exports(entry + inject + presented, checks=True)
        with self.assertRaisesRegex(SystemExit, "NativeActivity"):
            verify_exports(inject + presented, checks=True)
        for symbol in (inject, presented):
            with self.subTest(symbol=symbol), self.assertRaisesRegex(SystemExit, "PorticoChecks"):
                verify_exports(entry + symbol, checks=True)
            with self.subTest(symbol=symbol), self.assertRaisesRegex(SystemExit, "PorticoChecks"):
                verify_exports(entry + symbol, checks=False)

    def test_elf_requires_arm64_platform_libraries_and_16k_segments(self):
        report = """Class: ELF64
  Machine: AArch64
  Data: 2's complement, little endian
  Type: DYN (Shared object file)
  LOAD 0x000000 0x000000 0x000000 0x08000 0x08000 R E 0x4000
  LOAD 0x010000 0x014000 0x014000 0x08000 0x08000 RW  0x4000
  0x00001 (NEEDED) Shared library: [libvulkan.so]
  0x0000e (SONAME) Library soname: [libportico_demo.so]
  Android              0x00000084 NT_ANDROID_TYPE_IDENT
   description data: 21 00 00 00 72 32 39 00
"""
        with tempfile.TemporaryDirectory() as temp:
            platform = Path(temp)
            (platform / "libvulkan.so").touch()
            verify_elf(report, DEMO, platform)
            for module in PLATFORM:
                name = f"libportico_{module}.so"
                with self.subTest(module=module), self.assertRaisesRegex(SystemExit, "Vulkan"):
                    verify_elf(report.replace(DEMO, name), name, platform)
            # The final read-only page must not contain subsequent writable
            # data. A shorter LOAD with no data after RELRO is still safe.
            relro = "  GNU_RELRO 0x010000 0x014000 0x014000 0x01000 0x04000 R 0x1\n"
            verify_elf(report + relro, DEMO, platform)
            unaligned = relro.replace("0x04000", "0x03000")
            with self.assertRaisesRegex(SystemExit, "RELRO"):
                verify_elf(report + unaligned, DEMO, platform)
            shorter = report.replace("0x08000 0x08000 RW", "0x02000 0x03000 RW") + unaligned
            verify_elf(shorter, DEMO, platform)
            with self.assertRaisesRegex(SystemExit, "RELRO"):
                verify_elf(shorter + "  LOAD 0x013000 0x017000 0x017000 0x100 0x100 RW 0x4000\n",
                           DEMO, platform)
            # The official Khronos Android build omits SONAME and targets API 26.
            verify_elf(report.replace("(SONAME)", "absent").replace("21 00", "1a 00"), LAYER, platform)
            for before, after in (("libportico_demo.so", "wrong.so"), ("little endian", "big endian"),
                                  ("21 00", "23 00"), ("0x4000", "0x6000"),
                                  ("Machine:", "INTERP 0x1000\n  Machine:"),
                                  ("AArch64", "ARM"), ("RW  0x4000", "RW  0x1000"),
                                  ("0x014000", "0x015000"), ("libvulkan.so", "libprivate.so")):
                with self.subTest(after=after), self.assertRaises(SystemExit):
                    verify_elf(report.replace(before, after), DEMO, platform)

    def test_import_checks_only_use_the_declared_dependency_closure(self):
        tools = Path("ndk/bin")
        sdk = Path("sdk/lib")
        platform = api33_libdir(tools)
        dependencies = {"libapp.so": ["libui.so", "libc.so"],
                        "libui.so": ["libgfx.so", "libc.so"],
                        "libgfx.so": ["libvulkan.so"],
                        "libunrelated.so": ["liblog.so"]}
        with patch("verify.subprocess.run") as run:
            run.return_value.returncode = 0
            verify_imports(tools, sdk, dependencies)
        self.assertEqual(run.call_count, len(dependencies))
        links = {}
        for call in run.call_args_list:
            args, = call.args
            self.assertIn("--no-allow-shlib-undefined", args)
            inputs = [path for path in args if isinstance(path, Path) and path.suffix == ".so"
                      and path.parent in (sdk, platform)]
            links[inputs[0].name] = set(inputs)
        self.assertEqual(links["libapp.so"], {sdk / "libapp.so", sdk / "libui.so", sdk / "libgfx.so",
                                              platform / "libc.so", platform / "libvulkan.so"})
        self.assertEqual(links["libgfx.so"], {sdk / "libgfx.so", platform / "libvulkan.so"})

    def test_api33_note_does_not_hide_newer_imports(self):
        # The Android CI job supplies the NDK. Other host test suites need no SDK.
        ndk = os.getenv("NDK_HOME") or os.getenv("ANDROID_NDK_HOME")
        if not ndk:
            self.skipTest("no NDK configured")
        prebuilt = Path(ndk) / "toolchains/llvm/prebuilt"
        tools = next(prebuilt.glob("*/bin"), None)
        if not tools or not (api33_libdir(tools).parent / "34/libandroid.so").is_file():
            self.skipTest("test needs NDK stubs through API 34")
        platform = api33_libdir(tools)
        newer = platform.parent / "34"
        with tempfile.TemporaryDirectory() as tmp:
            lib = Path(tmp) / "libprobe.so"
            # Only the API 34 stubs supply these two symbols. Link them into
            # an otherwise valid API 33 library, then check the final binary.
            source = """
IMPORT int AConfiguration_getGrammaticalGender(void *);
IMPORT int close_range(unsigned, unsigned, int);
int probe(void *config) {
#ifdef OPTIONAL
    if (!AConfiguration_getGrammaticalGender || !close_range)
        return -1;
#endif
    return AConfiguration_getGrammaticalGender(config) + close_range(0, 1, 0);
}
"""
            for weak in (False, True):
                flags = ["-DOPTIONAL", "-DIMPORT=[[gnu::weak]] extern"] if weak else ["-DIMPORT=extern"]
                subprocess.run([tools / "clang", "--target=aarch64-linux-android33", "-shared", *flags,
                                "-std=c23", "-fPIC", "-Wl,-soname,libprobe.so", "-Wl,--no-undefined",
                                "-Wl,-z,max-page-size=16384,-z,common-page-size=16384",
                                "-x", "c", "-", "-x", "none", newer / "libandroid.so",
                                newer / "libc.so", "-o", lib],
                               input=source, text=True, check=True, timeout=30)
                report = output(tools / "llvm-readelf", "-h", "-lW", "-d", "-n", lib)
                deps = {lib.name: verify_elf(report, lib.name, platform)}
                if weak:
                    verify_imports(tools, lib.parent, deps)
                else:
                    with self.assertRaisesRegex(SystemExit, "API 33") as error:
                        verify_imports(tools, lib.parent, deps)
                    self.assertIn("AConfiguration_getGrammaticalGender", str(error.exception))
                    self.assertIn("close_range@LIBC_U", str(error.exception))


if __name__ == "__main__":
    unittest.main()
