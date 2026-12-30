#!/usr/bin/env python3
"""Run Wayland conformance tests or a bounded workload on a private headless Sway display."""

import argparse
from contextlib import contextmanager, nullcontext
from itertools import chain, pairwise
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import time

PROBES = Path(__file__).resolve().parents[1] / "probes"
sys.path.insert(0, str(PROBES))

import analyze_wayland_pace as pace

VALIDATION = re.compile(
    r"\b(?:validation[ \t]+error\b|VUID-[\w-]+|SYNC-HAZARD\b|vulkan-validation:0:)",
    re.IGNORECASE,
)
DRIVER_OVERRIDES = ("VK_DRIVER_FILES", "VK_ICD_FILENAMES", "VK_LOADER_DRIVERS_SELECT")
# The configure-order probe must actually resize on its fullscreen transition.
CONFORMANCE_CONFIG = """xwayland disable
output HEADLESS-1 resolution 640x480
for_window [app_id="^org[.]portico[.]configure-order$"] floating enable
for_window [app_id="^org[.]portico[.]viewport$"] floating enable
"""
SOAK_CONFIG = """xwayland disable
output HEADLESS-1 resolution 1280x800
default_border none
for_window [app_id=".+"] floating enable, resize set width 920 px height 600 px, move position center
"""


def environment(root, *, soak, vulkan_icd=None):
    # No inherited display, preconnected Wayland FD, desktop IPC or session bus.
    env = {key: os.environ[key] for key in (
        "PATH", "LD_LIBRARY_PATH", "VK_LAYER_PATH", "VK_INSTANCE_LAYERS",
        "VK_LAYER_ENABLES", "VK_LAYER_SETTINGS_PATH", "FONTCONFIG_FILE",
    ) if key in os.environ}
    for key in ("HOME", "XDG_RUNTIME_DIR", "XDG_CONFIG_HOME", "XDG_DATA_HOME",
                "XDG_STATE_HOME", "XDG_CACHE_HOME", "TMPDIR"):
        path = root / key
        path.mkdir(mode=0o700)
        env[key] = str(path)
    env.update(LANG="C.UTF-8", WLR_BACKENDS="headless", WLR_HEADLESS_OUTPUTS="1",
               WLR_RENDERER="pixman", WLR_LIBINPUT_NO_DEVICES="1",
               OPTICS_GFX_ALLOW_SOFTWARE_DEVICE="1", DBUS_SESSION_BUS_ADDRESS=f"unix:path={root}/no-bus")
    if soak:
        # Never select the host driver implicitly in a CI measurement.
        if vulkan_icd is not None:
            icd = vulkan_icd.resolve(strict=True)
            if not icd.is_file() or os.pathsep in str(icd):
                raise ValueError("expected a single Vulkan ICD manifest file")
            env.update(VK_DRIVER_FILES=str(icd), WLR_RENDERER="gles2")
        env["PORTICO_TRACE_PACE_FILE"] = str(root / "shutdown.trace")
        if "VK_LAYER_KHRONOS_validation" in env.get("VK_INSTANCE_LAYERS", "").split(":"):
            env["VK_LOADER_DEBUG"] = "layer"
    else:
        # Local conformance runs may select a physical GPU and a compatible compositor.
        for key in (*DRIVER_OVERRIDES, "WLR_RENDERER", "WLR_LIBINPUT_NO_DEVICES", "OPTICS_TEST_REQUIRE_ALL"):
            if os.environ.get(key):
                env[key] = os.environ[key]
    if not any(key in env for key in DRIVER_OVERRIDES):
        env["VK_LOADER_DRIVERS_SELECT"] = "lvp_icd.*"
    return env


@contextmanager
def bounded(command, env, log, seconds):
    # Independent process groups and watchdogs also cover a lost CI controller.
    with log.open("xb") if log else nullcontext() as output:
        proc = subprocess.Popen(["timeout", "-k", "5", str(seconds), *command],
                                stdout=output, stderr=subprocess.STDOUT if log else None,
                                stdin=subprocess.DEVNULL, env=env, start_new_session=True)
        try:
            yield proc
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=7)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait(timeout=2)


def ipc(env, operation, *args):
    data = subprocess.check_output(
        ["swaymsg", "-s", env["SWAYSOCK"], "-r", "-t", operation, *args],
        env=env, timeout=3,
    )
    return json.loads(data)


def connect(sway, env, timeout):
    runtime = Path(env["XDG_RUNTIME_DIR"])
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline and sway.poll() is None:
        displays = [p for p in runtime.glob("wayland-*") if p.is_socket()]
        sockets = [p for p in runtime.glob("sway-ipc.*.sock") if p.is_socket()]
        if len(displays) == len(sockets) == 1:
            env.update(WAYLAND_DISPLAY=displays[0].name, SWAYSOCK=str(sockets[0]))
            outputs = ipc(env, "get_outputs")
            if len(outputs) != 1 or outputs[0]["name"] != "HEADLESS-1":
                raise RuntimeError("expected exactly one private headless output")
            return
        time.sleep(0.1)
    raise RuntimeError("private Sway did not start")


@contextmanager
def compositor(args):
    soak = args.mode == "soak"
    with tempfile.TemporaryDirectory(prefix="portico-wayland-", dir="/tmp") as tmp:
        root = Path(tmp)
        env = environment(root, soak=soak, vulkan_icd=args.vulkan_icd if soak else None)
        config = root / "sway.conf"
        config.write_text(SOAK_CONFIG if soak else CONFORMANCE_CONFIG)
        log = args.output / "sway.log" if soak else None
        with bounded(["sway", "-c", config], env, log, args.seconds + 35 if soak else 150) as sway:
            connect(sway, env, 10 if soak else 5)
            yield env
            if sway.poll() is not None:
                raise RuntimeError("private Sway exited early")


def conformance(args):
    with compositor(args) as env:
        env.update(OPTICS_TEST_REQUIRE_CONFORMS="1", OPTICS_TEST_VIRTUAL_POINTER="1",
                   OPTICS_TEST_REQUIRE_FULLSCREEN_RESIZE="1")
        command = ["meson", "test", "-C", args.build, "--suite", "conformance",
                   "--print-errorlogs", *args.extra]
        with bounded(command, env, None, 150) as tests:
            return tests.wait(timeout=157)


def windows(node):
    if node.get("app_id"):
        yield node
    for child in node["nodes"] + node["floating_nodes"]:
        yield from windows(child)


def command(env, text):
    reply = ipc(env, "command", text)
    if not reply or not all(item["success"] for item in reply):
        raise RuntimeError(f"Sway refused interaction: {reply}")


def drag_size(step):
    # Reverse at the endpoints without issuing two identical commands.
    position = 72 - abs(step % 144 - 72)
    return 640 + 6 * position, 400 + 4 * position


def interact(env, client, log, deadline, *, drag=False):
    # Confirm both IPC acceptance and the resulting window geometry.
    # No clicks, key presses or application-specific actions.
    target = None
    count = 0
    with log.open("x") as output:
        while time.monotonic() < deadline and client.poll() is None:
            views = list(windows(ipc(env, "get_tree")))
            if not views:
                time.sleep(0.1)
                continue
            if len(views) != 1:
                raise RuntimeError("expected one mapped Wayland application")
            view = views[0]
            identifier = int(view["id"])
            if target is not None and target != identifier:
                raise RuntimeError("client window replaced during interaction")
            target = identifier
            start = time.monotonic()
            if drag:
                width, height = drag_size(count)
                cursor = {}
            else:
                width, height, x, y = ((960, 620, 480, 330), (880, 560, 720, 430))[count % 2]
                command(env, f"seat seat0 cursor set {x} {y}")
                cursor = dict(cursor_x=x, cursor_y=y)
            # The first floating transaction may still be settling when the
            # window appears. Retry an absolute size until get_tree confirms it.
            retry_at = 0
            wait_until = min(deadline, time.monotonic() + 4)
            size = None
            while time.monotonic() < wait_until and client.poll() is None:
                if time.monotonic() >= retry_at:
                    command(env, f"[con_id={target}] resize set width {width} px height {height} px")
                    retry_at = time.monotonic() + 1
                time.sleep(0.012 if drag else 0.1)
                updated = [v for v in windows(ipc(env, "get_tree")) if v["id"] == target]
                if updated:
                    rect = updated[0]["rect"]
                    size = (rect["width"], rect["height"])
                    if size == (width, height):
                        break
            if size != (width, height):
                if time.monotonic() >= deadline or client.poll() is not None:
                    break
                raise RuntimeError(f"Sway resize expected {width}x{height}, observed {size}")
            count += 1
            print(json.dumps(dict(time_ns=time.monotonic_ns(), width=width, height=height,
                                  **cursor)), file=output, flush=True)
            # Vary the arrival phase against a 60 Hz refresh. Never queue
            # catch-up commands if confirmation took longer than one step.
            time.sleep(max(0, start + 0.044 - time.monotonic()) if drag else 0.55)
    return count


def exercise(args, summary):
    out = args.output
    with compositor(args) as env:
        summary["compositor_renderer"] = env["WLR_RENDERER"]
        summary["vulkan_icd"] = (Path(env["VK_DRIVER_FILES"]).name if "VK_DRIVER_FILES" in env
                                 else env["VK_LOADER_DRIVERS_SELECT"])
        command = [sys.executable, "-B", PROBES / "capture_wayland_pace.py",
                   "--duration", str(args.seconds), out / "pace.log", "--", *args.command]
        summary["started_ns"] = time.monotonic_ns()
        with bounded(command, env, out / "client.log", args.seconds + 12) as client:
            if args.workload in ("interaction", "drag"):
                # Leave the final half second for the collector to terminate
                # its application without racing an IPC size observation.
                deadline = summary["started_ns"] / 1e9 + args.seconds - 0.5
                summary["verified_resizes"] = interact(env, client, out / "interaction.jsonl",
                                                       deadline, drag=args.workload == "drag")
            summary["capture_status"] = client.wait(timeout=args.seconds + 15)
            summary["capture_elapsed_s"] = (time.monotonic_ns() - summary["started_ns"]) / 1e9


def analyze(args, summary):
    def timeout(*_):
        raise TimeoutError("pacing analysis exceeded 90 seconds")

    # Headless Sway may provide no wp_presentation feedback. Check WSI submissions.
    out = args.output
    stamps = []
    previous = signal.signal(signal.SIGALRM, timeout)
    signal.alarm(90)
    try:
        with (out / "analysis.json").open("x") as report, (out / "pace.log").open() as trace:
            analysis = pace.analyze(trace, 60.0, "headless", args.workload, submitted_ns=stamps)
            print(json.dumps(analysis, indent=2, allow_nan=False), file=report)
    except (KeyError, OverflowError) as error:
        raise ValueError(f"invalid pacing trace: {error}") from error
    finally:
        signal.alarm(0)
        signal.signal(signal.SIGALRM, previous)

    for key in ("present_results", "callback_timeouts", "observed_submission_stalls",
                "slowest_submission", "resize_latency", "resize_pacing"):
        summary[key] = analysis[key]
    if any(code != 0 for code in analysis["present_results"]):
        raise RuntimeError("unsuccessful WSI submission, see present_results")
    if len(stamps) < 2:
        raise RuntimeError("too few successful presentations")
    start = summary["started_ns"]
    span = (stamps[-1] - stamps[0]) / 1e9
    elapsed = ((stamp - start) / 1e9 for stamp in stamps)
    gap = max(b - a for a, b in pairwise(chain([0], elapsed, [args.seconds])))
    summary.update(successful_submissions=len(stamps), submission_span_s=span,
                   longest_submission_gap_s=gap)
    if span < max(args.seconds * 0.5, args.seconds - 15) or gap > 15:
        raise RuntimeError("client did not sustain successful submissions")
    if args.workload in ("interaction", "drag"):
        minimum = max(2, args.seconds // 3)
        if summary.get("verified_resizes", 0) < minimum:
            raise RuntimeError("insufficient verified interaction")
        # IPC can report pending geometry before a transaction completes.
        # Coalescing is legal, so check real submissions independently.
        latency = analysis["resize_latency"]
        if not latency or latency["matched"] < minimum:
            raise RuntimeError("insufficient submitted resize generations")
    if analysis["observed_submission_stalls"]:
        raise RuntimeError("Wayland watchdog reported a submission stall")
    if "incomplete_trace" in analysis["reasons"]:
        raise RuntimeError("incomplete pacing trace")
    if analysis["invalid_feedback_pulses"]:
        raise RuntimeError("unmatched or repeated Wayland feedback events")


def soak(args):
    summary = dict(output="headless", release_gate="not_evaluated", workload=args.workload,
                   requested_seconds=args.seconds, errors=[])
    try:
        exercise(args, summary)
        if summary["capture_status"] != 0:
            summary["errors"].append(f"capture failed with status {summary['capture_status']}, see client.log")
        elif summary["capture_elapsed_s"] < args.seconds:
            summary["errors"].append("client exited before the end of the requested interval")
        analyze(args, summary)
    except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as error:
        summary["errors"].append(str(error))
    requested = "VK_LAYER_KHRONOS_validation" in os.environ.get("VK_INSTANCE_LAYERS", "").split(":")
    inserted = False
    for log in ("client.log", "sway.log"):
        path = args.output / log
        if path.exists():
            with path.open(errors="replace") as lines:
                for i, line in enumerate(lines, 1):
                    if log == "client.log" and "Insert" in line and "VK_LAYER_KHRONOS_validation" in line:
                        inserted = True
                    if log == "client.log" and "device created: " in line and " (gfx q=" in line:
                        summary["vulkan_device"] = line.split("device created: ", 1)[1].split(" (gfx q=", 1)[0]
                    if VALIDATION.search(line):
                        summary["errors"].append(f"{log}:{i}: {line.strip()[:500]}")
                        break
    if requested:
        summary["validation_layer_inserted"] = inserted
        if not inserted:
            summary["errors"].append("Vulkan loader did not report inserting the requested Khronos layer")
    result = json.dumps(summary, indent=2)
    (args.output / "soak.json").write_text(result + "\n")
    print(result)
    return int(bool(summary["errors"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    check = modes.add_parser("conformance", help="run the Meson conformance suite")
    check.add_argument("build", nargs="?", default="build")
    check.add_argument("extra", nargs=argparse.REMAINDER, help="additional Meson test arguments")
    client = modes.add_parser("run", help="run a test executable on the private display")
    client.add_argument("command", nargs=argparse.REMAINDER)
    run = modes.add_parser("soak", help="capture and check sustained Wayland submissions")
    run.add_argument("--vulkan-icd", type=Path, metavar="MANIFEST",
                     help="use this single Vulkan ICD and headless GLES2 instead of Lavapipe and Pixman")
    run.add_argument("output", type=Path)
    run.add_argument("seconds", type=int)
    run.add_argument("workload", choices=("continuous", "interaction", "drag"))
    run.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.mode == "conformance":
        return conformance(args)
    if args.mode == "run":
        if not args.command:
            client.error("provide a test executable")
        with compositor(args) as env, bounded(args.command, env, None, 60) as test:
            return test.wait(timeout=67)
    if args.command[:1] == ["--"]:
        args.command = args.command[1:]
    if not args.command or not 5 <= args.seconds <= 86400:
        run.error("provide a command and a duration between 5 and 86400 seconds")
    args.output.mkdir(parents=True, exist_ok=True)
    if any(args.output.iterdir()):
        run.error("output directory must be empty")
    return soak(args)


def terminate(signum, _frame):
    # Unwind the process groups and private display on CI cancellation.
    sys.exit(128 + signum)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, terminate)
    try:
        sys.exit(main())
    except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
