"""Offline fixtures for the Wayland pacing diagnostic. No GPU or display needed."""

from contextlib import redirect_stderr, suppress
import gzip
import io
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

TOOLS = Path(__file__).resolve().parents[4] / "tools"
PROBES = TOOLS / "probes"
sys.path[:0] = [str(PROBES), str(TOOLS / "ci")]

import capture_wayland_pace as collector
import wayland
from analyze_wayland_pace import HEADER, SECOND, STALL_NS, analyze, statistics_ns

START = HEADER + "1\n"


# Run a single bounded writer fixture with the requested SIGTERM behavior.
WRITER = r"""
import os, signal, socket, sys

signal.alarm(12)
sock = socket.socket(fileno=int(os.environ["PORTICO_TRACE_PACE_FD"]))

def finish(*_):
    sock.send(b"main time_ns=2 pulse=1 acquire begin=1 ordinal=2\n")
    sys.exit(0)

signal.signal(signal.SIGTERM, {
    "default": signal.SIG_DFL, "graceful": finish, "ignore": signal.SIG_IGN, "exit": signal.SIG_DFL,
}[sys.argv[1]])
sock.send(sys.argv[2].encode())
sock.send(b"main time_ns=1 pulse=1 acquire begin=1 ordinal=1\n")
if sys.argv[1] != "exit":
    signal.pause()
"""


def writer(mode, header=START):
    return [sys.executable, "-B", "-c", WRITER, mode, header]


class Capture(unittest.TestCase):
    def setUp(self):
        self.output = Path(self.enterContext(tempfile.TemporaryDirectory())) / "trace.live"

    def check_failure(self, command, status, message):
        with redirect_stderr(io.StringIO()) as err:
            self.assertEqual(collector.capture(self.output, command, duration=5), status)
        self.assertIn(message, err.getvalue())

    def test_missing_binary_removes_output(self):
        self.check_failure([self.output.with_name("missing")], 127, "Failed to launch")
        self.assertFalse(self.output.exists())

    def test_existing_output_is_preserved(self):
        self.output.write_bytes(b"preserve")
        self.check_failure([sys.executable, "-c", "pass"], 1, "already exists")
        self.assertEqual(self.output.read_bytes(), b"preserve")

    def test_missing_header_fails_after_clean_exit(self):
        self.check_failure([sys.executable, "-c", "pass"], 1, "pacing header")

    def test_clean_exit_before_duration_and_malformed_header_fail(self):
        for header, error in ((START, "requested duration"),
                              ("# portico Wayland pacing bad\n", "pacing header")):
            self.check_failure(writer("exit", header), 1, error)
            self.output.unlink()

    def first_sample(self):
        return self.output.exists() and b"ordinal=1" in self.output.read_bytes()

    def bounded_capture(self, mode, expected):
        # Don't charge interpreter startup to the short capture duration.
        start = time.monotonic()

        def clock():
            now = time.monotonic()
            return start if now - start < 5 and not self.first_sample() else now

        with patch.object(collector, "monotonic", clock):
            status = collector.capture(self.output, writer(mode), duration=0.1, grace=0.5)
        self.assertEqual(status, expected)
        self.assertTrue(self.first_sample())
        self.assertTrue(self.output.read_text().startswith(START))

    def test_duration_default_termination(self):
        self.bounded_capture("default", 0)

    def test_duration_graceful_shutdown(self):
        self.bounded_capture("graceful", 0)
        self.assertIn("ordinal=2", self.output.read_text())

    def test_duration_kills_unresponsive_child(self):
        self.bounded_capture("ignore", 128 + signal.SIGKILL)

    def test_external_sigterm_drains_final_sample(self):
        self.interrupt_capture([], 0)

    def test_external_sigterm_cannot_complete_a_timed_capture(self):
        self.interrupt_capture(["--duration", "30"], 128 + signal.SIGTERM)

    def interrupt_capture(self, options, expected):
        proc = subprocess.Popen(
            [sys.executable, "-B", collector.__file__, *options, self.output, "--", *writer("graceful")],
            stderr=subprocess.PIPE, text=True, start_new_session=True,
        )
        try:
            deadline = time.monotonic() + 8
            while not self.first_sample():
                self.assertIsNone(proc.poll(), "collector exited during startup")
                self.assertLess(time.monotonic(), deadline, "timed out waiting for first sample")
                time.sleep(0.02)
            proc.terminate()
            _, err = proc.communicate(timeout=5)
        except BaseException:
            # The writer can outlive the collector and retain the pipe.
            with suppress(ProcessLookupError):
                os.killpg(proc.pid, signal.SIGKILL)
            proc.communicate(timeout=2)
            raise
        self.assertEqual(proc.returncode, expected, err)
        self.assertTrue(self.output.read_text().startswith(START))
        self.assertIn("ordinal=2", self.output.read_text())

    def test_invalid_duration(self):
        for bad in ("0", "-1", "nan", "inf", "abc"):
            args = [collector.__file__, "--duration", bad, str(self.output), "--", "true"]
            with self.subTest(duration=bad), patch.object(sys, "argv", args):
                with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as result:
                    collector.main()
                self.assertEqual(result.exception.code, 2)


def sample(index, stamp, flags=7, arrival=None, pulse=0, feedback=None):
    seconds, nanos = divmod(stamp, SECOND)
    now = stamp if arrival is None else arrival
    return (
        f"main time_ns={now} pulse={pulse} presented feedback={feedback or pulse or 3} seconds={seconds} "
        f"nanoseconds={nanos} refresh_ns=50000000 sequence={index} flags={flags} ordinal={index}\n"
    )


def continuous(*, unpaired=False):
    yield START
    for i in range(1, 36_002):
        now = (i - 1) * STALL_NS
        if unpaired and i == 2:
            yield (f"presenter time_ns={now // 2} pulse=0 present result=0 "
                   "width=320 height=200 ordinal=2\n")
        ordinal = i + int(unpaired and i >= 2)
        yield f"main time_ns={now} pulse={i} request feedback=3 ordinal={2*i-1}\n"
        yield (f"presenter time_ns={now} pulse={i} present result=0 width=320 height=200 "
               f"wsi_ns=1 ordinal={ordinal}\n")
        yield sample(2 * i, now, pulse=i, feedback=3)


def requests(*pulses):
    return [f"main time_ns=0 pulse={pulse} request feedback={pulse} ordinal={i}\n"
            for i, pulse in enumerate(pulses, 1)]


class Analyze(unittest.TestCase):
    def test_display_isolation_and_driver_selection(self):
        host = dict(WAYLAND_SOCKET="5", WAYLAND_DISPLAY="wayland-0", SWAYSOCK="host.sock",
                    DISPLAY=":0", DBUS_SESSION_BUS_ADDRESS="unix:path=/tmp/bus",
                    WLR_RENDERER="gles2", VK_DRIVER_FILES="hardware.json")
        with patch.dict(os.environ, host, clear=True):
            for soak in (False, True):
                with self.subTest(soak=soak), tempfile.TemporaryDirectory() as tmp:
                    env = wayland.environment(Path(tmp), soak=soak)
                    for name in ("WAYLAND_SOCKET", "WAYLAND_DISPLAY", "SWAYSOCK", "DISPLAY"):
                        self.assertNotIn(name, env)
                    self.assertNotEqual(env["DBUS_SESSION_BUS_ADDRESS"], host["DBUS_SESSION_BUS_ADDRESS"])
                    if soak:
                        self.assertEqual(env["WLR_RENDERER"], "pixman")
                        self.assertEqual(env["VK_LOADER_DRIVERS_SELECT"], "lvp_icd.*")
                        self.assertNotIn("VK_DRIVER_FILES", env)
                    else:
                        self.assertEqual(env["WLR_RENDERER"], "gles2")
                        self.assertEqual(env["VK_DRIVER_FILES"], "hardware.json")
                        self.assertNotIn("VK_LOADER_DRIVERS_SELECT", env)

    def test_explicit_soak_driver_still_uses_a_private_display(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {
            "VK_DRIVER_FILES": "host.json", "VK_LOADER_DRIVERS_SELECT": "host*",
            "WLR_BACKENDS": "wayland", "SWAYSOCK": "/tmp/host.sock",
        }):
            root = Path(tmp)
            driver = root / "chosen.json"
            driver.touch()
            env = wayland.environment(root, soak=True, vulkan_icd=driver)
            self.assertEqual(env["VK_DRIVER_FILES"], str(driver.resolve()))
            self.assertNotIn("VK_LOADER_DRIVERS_SELECT", env)
            self.assertNotIn("SWAYSOCK", env)
            self.assertEqual(env["WLR_BACKENDS"], "headless")
            self.assertEqual(env["WLR_RENDERER"], "gles2")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with self.assertRaises(ValueError):
                wayland.environment(root, soak=True, vulkan_icd=root)

    def test_nearest_rank(self):
        self.assertEqual(statistics_ns(range(1, 1001)), {
            "p50": 500, "p99": 990, "p999": 999, "maximum": 1000,
        })

    def test_resize_uses_first_success_per_generation_across_writers(self):
        # The old pulse at configure time is unrelated. A failed attempt and
        # later frames of the same generation must not enter the distribution.
        trace = [
            START, "main time_ns=1000000 pulse=1 request feedback=3\n",
            "main time_ns=2000000 pulse=1 resize generation=12 width=320 height=200\n",
            "main time_ns=3000000 pulse=2 request feedback=4\n",
            "main time_ns=5000000 pulse=3 request feedback=5\n",
            sample(1, 777 * SECOND, arrival=20000000, pulse=3, feedback=5),
            "main time_ns=22000000 pulse=3 resize generation=13 width=400 height=200\n",
            "main time_ns=23000000 pulse=5 request feedback=6\n",
            "presenter time_ns=4000000 pulse=2 present generation=12 result=1 wsi_ns=9000000\n",
            "presenter time_ns=15000000 pulse=3 present generation=12 result=0 width=640 height=400 "
            "acquire_ns=2000000 record_ns=3000000 submit_ns=4000000 wsi_ns=250000\n",
            "presenter time_ns=21000000 pulse=4 present generation=12 result=0 wsi_ns=5000000\n",
            "presenter time_ns=25000000 pulse=5 present generation=13 result=0 wsi_ns=0\n",
        ]
        latency = analyze(trace, 60)["resize_latency"]
        self.assertEqual((latency["count"], latency["matched"], latency["unmatched"]), (2, 2, 0))
        self.assertEqual(latency["configure_to_present_ms"], {
            "count": 2, "unknown": 0, "p50": 3, "p99": 13, "p999": 13, "maximum": 13,
        })
        self.assertEqual(latency["configure_to_request_ms"]["maximum"], 3)
        self.assertEqual(latency["request_to_present_ms"]["maximum"], 10)
        self.assertEqual(latency["wsi_ms"]["maximum"], 0.25)
        self.assertEqual(latency["wsi_ms"]["p50"], 0)
        self.assertEqual(latency["cropped_unknown"], 2)
        self.assertEqual(latency["recreated_unknown"], 2)
        for key, expected in (("acquire_ms", 2), ("record_ms", 3), ("submit_ms", 4)):
            self.assertEqual(latency[key]["unknown"], 1)
            self.assertEqual(latency[key]["maximum"], expected)

    def test_resize_cost_and_storage_are_independent_of_logical_dimensions(self):
        trace = [START]
        for generation, fields in enumerate((
            "backing_width=640 backing_height=400 resize_ns=0",
            "backing_width=800 backing_height=400 resize_ns=0",
            "backing_width=640 backing_height=480 resize_ns=1500000",
            "backing_width=800 backing_height=300 resize_ns=-1",
            "backing_width=800",
        ), 1):
            trace.append(f"main time_ns={generation * SECOND} pulse=0 resize generation={generation} "
                         "width=320 height=200\n")
            trace.append(f"presenter time_ns={generation * SECOND + 3000000} pulse={generation} "
                         f"present generation={generation} result=0 width=640 height=400 "
                         f"acquire_ns=2000000 {fields}\n")
        latency = analyze(trace, 60)["resize_latency"]
        self.assertEqual((latency["cropped"], latency["cropped_unknown"]), (2, 2))
        self.assertEqual((latency["recreated"], latency["recreated_unknown"]), (1, 2))
        self.assertEqual(latency["resize_ms"], {
            "count": 3, "unknown": 2, "p50": 0, "p99": 1.5, "p999": 1.5, "maximum": 1.5,
        })
        self.assertEqual(latency["acquire_ms"]["maximum"], 2)

    def test_resize_never_guesses_the_generation_or_chooses_a_later_frame(self):
        resize = "main time_ns=10 pulse=1 resize width=320 height=200 "
        present = "presenter time_ns={} pulse={} present result=0 width=320 height=200 "
        trace = [START, resize, resize + "generation=0", resize + "generation=bad",
                 resize + "generation=2", resize + "generation=2",  # duplicate
                 resize + "generation=3", resize + "generation=4", resize + "generation=5",
                 present.format(11, 1), present.format(12, 2) + "generation=2",
                 present.format(13, 3) + "generation=3", present.format(13, 4) + "generation=3",
                 present.format(9, 5) + "generation=4", present.format(14, 6) + "generation=4",
                 present.format(15, 7) + "generation=6"]
        latency = analyze(trace, 60)["resize_latency"]
        self.assertEqual((latency["count"], latency["matched"], latency["unmatched"]), (8, 0, 8))
        self.assertIsNone(latency["configure_to_present_ms"]["p99"])
        self.assertEqual(latency["configure_to_request_ms"]["unknown"], 8)
        self.assertIsNone(analyze([START, *trace[9:]], 60)["resize_latency"])

    def test_resize_missing_or_ambiguous_request_leaves_direct_measurements_intact(self):
        configure = "main time_ns=10 pulse=2 resize generation=42 width=320 height=200\n"
        present = ("presenter time_ns=30 pulse=8 present generation=42 result=0 "
                   "wsi_ns=15 acquire_ns=-1 record_ns=unknown\n")
        request = "main time_ns={} pulse=8 request feedback=42\n"
        for extra in ([], [request.format(9)], [request.format(31)],
                      [request.format(11), request.format(12)],
                      [request.format(11), "main time_ns=12 pulse=8 present generation=42 result=1\n"]):
            with self.subTest(extra=extra):
                latency = analyze([START, present, configure, *extra], 60)["resize_latency"]
                self.assertEqual(latency["matched"], 1)
                self.assertEqual(latency["configure_to_present_ms"]["p50"], 0.00002)
                self.assertEqual(latency["wsi_ms"]["p50"], 0.000015)
                for key in ("configure_to_request_ms", "request_to_present_ms", "acquire_ms", "record_ms"):
                    self.assertEqual(latency[key]["unknown"], 1)
                    self.assertIsNone(latency[key]["maximum"])

    def test_resize_intervals_match_displayed_buffers_across_writers(self):
        # Shutdown dumps can contain the entire main stream before the presenter.
        trace = [START, *requests(10, 11, 12, 13, 14), sample(6, 0, pulse=10),
                 sample(7, 16_000_000, pulse=11),
                 "main time_ns=17000000 pulse=12 discarded feedback=12 ordinal=8\n",
                 sample(9, 48_000_000, pulse=13), sample(10, 64_000_000, pulse=14)]
        for i, width in enumerate((640, 640, 800, 800, 800), 1):
            trace.append(f"presenter time_ns={i} pulse={i+9} present generation={i} "
                         f"width={width} height=480 result=0 wsi_ns=1 ordinal={i}\n")
        report = analyze(trace, 60, workload="continuous")
        groups = report["intervals_by_size"]
        self.assertEqual(groups["unchanged"]["count"], 2)
        self.assertEqual(groups["resized"]["count"], 1)
        self.assertEqual(groups["resized"]["over_1_5_periods"], 1)
        self.assertEqual(groups["resized"]["intervals_ms"]["p99"], 32)
        self.assertEqual(groups["unknown"]["count"], 0)
        self.assertEqual(report["positive_intervals"], 3)
        self.assertEqual(report["intervals_ms"]["p99"], 32)
        self.assertIn("p99_missing_or_over_limit", report["reasons"])
        # Historical traces can have geometry without configure events.
        pacing = report["resize_pacing"]
        self.assertEqual((pacing["count"], pacing["matched"], pacing["unmatched"]), (1, 0, 1))
        self.assertEqual(pacing["unmatched_over_1_5_periods"], 1)

    def test_resize_pacing_uses_signed_client_offsets_and_display_intervals(self):
        # The late pulse 9 must not displace the previous displayed pulse 10.
        # Pulse 11 finishes before feedback 10, pulse 12 after feedback 12.
        base = 777 * SECOND
        trace = [
            START, *requests(9, 10),
            "main time_ns=8000000 pulse=9 resize generation=41 width=320 height=200\n",
            "main time_ns=9000000 pulse=11 request feedback=11\n",
            sample(5, base, arrival=12000000, pulse=10),
            sample(6, base - 10000000, arrival=13000000, pulse=9),
            sample(7, base + 30000000, arrival=15000000, pulse=11),
            "main time_ns=20000000 pulse=11 resize generation=42 width=330 height=200\n",
            "main time_ns=21000000 pulse=12 request feedback=12\n",
            sample(10, base + 55000000, arrival=50000000, pulse=12),
            "main time_ns=57000000 pulse=12 resize generation=43 width=340 height=200\n",
            "main time_ns=58000000 pulse=13 request feedback=13\n",
            sample(13, base + 81000000, arrival=70000000, pulse=13),
            "presenter time_ns=1000000 pulse=10 present result=0 width=600 height=400\n",
            "presenter time_ns=10000000 pulse=11 present result=0 generation=41 "
            "width=640 height=400 resize_ns=1500\n",
            "presenter time_ns=52000000 pulse=12 present result=0 generation=42 "
            "width=660 height=400 resize_ns=0\n",
            "presenter time_ns=59000000 pulse=13 present result=0 generation=43 "
            "width=680 height=400 resize_ns=-1\n",
        ]
        report = analyze(trace, 60)
        self.assertEqual(report["nonmonotonic"], 1)
        pacing = report["resize_pacing"]
        self.assertEqual((pacing["count"], pacing["matched"], pacing["unmatched"]), (3, 3, 0))
        for name, slow, configure, present, feedback in (
                ("recreated", 1, -4, -2, 7), ("not_recreated", 0, 5, 37, 30),
                ("unknown", 1, 7, 9, 13)):
            with self.subTest(group=name):
                group = pacing[name]
                self.assertEqual((group["count"], group["over_1_5_periods"]), (1, slow))
                self.assertEqual(group["previous_feedback_to_configure_ms"]["p50"], configure)
                self.assertEqual(group["previous_feedback_to_present_ms"]["p50"], present)
                self.assertEqual(group["configure_to_feedback_ms"]["p50"], feedback)

    def test_resize_pacing_requires_the_displayed_pulse_to_be_the_first_success(self):
        resize = "main time_ns=1 pulse=1 resize generation=8 width=400 height=200\n"
        prior = "presenter time_ns={} pulse=2 present result=0 generation=8 width=400 height=200\n"
        for extra in ([resize, resize], [resize, prior.format(4)], [resize, prior.format(5)],
                      ["main time_ns=2 pulse=1 resize generation=9 width=400 height=200\n"]):
            with self.subTest(extra=extra):
                trace = [START, *requests(1, 2, 3),
                         sample(4, 0, pulse=1), *extra,
                         "main time_ns=4 pulse=2 discarded feedback=2\n",
                         sample(6, STALL_NS, pulse=3),
                         "presenter time_ns=0 pulse=1 present result=0 width=320 height=200\n",
                         "presenter time_ns=5 pulse=3 present result=0 generation=8 "
                         "width=400 height=200 resize_ns=1\n"]
                pacing = analyze(trace, 60)["resize_pacing"]
                self.assertEqual((pacing["count"], pacing["matched"], pacing["unmatched"]), (1, 0, 1))
                self.assertEqual(pacing["unmatched_over_1_5_periods"], 1)
                self.assertEqual(pacing["unknown"]["count"], 0)
                self.assertIsNone(pacing["recreated"]["configure_to_feedback_ms"]["p99"])

    def test_ambiguous_and_legacy_pulses_remain_in_the_totals(self):
        trace = [START]
        for i in range(7):
            trace.append(sample(i + 1, i * 16_000_000, pulse=i))
        for i, (pulse, result) in enumerate(((1, 0), (2, 9), (2, 0), (3, 0), (4, 1), (5, 0)), 1):
            trace.append(f"presenter time_ns={i} pulse={pulse} present width=640 height=480 "
                         f"result={result} wsi_ns=1 ordinal={i}\n")
        trace.append("presenter time_ns=7 pulse=6 present result=0 wsi_ns=1 ordinal=7\n")
        report = analyze(trace, 60)
        self.assertEqual(report["intervals_by_size"]["unknown"]["count"], 6)
        self.assertEqual(report["positive_intervals"], 6)

    def test_late_feedback_cannot_move_the_interval_baseline(self):
        trace = [START, *requests(8, 9, 10, 11), sample(5, 16_000_000, pulse=10),
                 sample(6, 16_000_000, pulse=9), sample(7, 12_000_000, pulse=8),
                 sample(8, 32_000_000, pulse=11)]
        for i in (1, 2):
            trace.append(f"presenter time_ns={i} pulse={i+9} present width=320 height=200 "
                         f"result=0 wsi_ns=1 ordinal={i}\n")
        report = analyze(trace, 60)
        self.assertEqual(report["nonmonotonic"], 2)
        self.assertEqual(report["duplicate_timestamps"], 1)
        self.assertEqual(report["unmatched_presented"], 2)
        self.assertEqual(report["intervals_ms"]["maximum"], 16)
        self.assertEqual(report["intervals_by_size"]["unchanged"]["count"], 1)

    def test_feedback_requires_one_matching_request_and_one_terminal_event(self):
        present = "presenter time_ns=0 pulse={} present width=320 height=200 result=0 wsi_ns=1 ordinal={}\n"
        for invalid in (sample(3, 0, pulse=1, feedback=8),
                        sample(3, 0, pulse=1) + sample(4, 1, pulse=1),
                        "main time_ns=0 pulse=1 discarded feedback=1 ordinal=3\n" + sample(4, 0, pulse=1)):
            trace = [START, *requests(1, 2), *invalid.splitlines(True), sample(5, STALL_NS, pulse=2),
                     present.format(1, 1), present.format(2, 2)]
            report = analyze(trace, 20)
            self.assertEqual(report["invalid_feedback_pulses"], 1)
            self.assertIn("invalid_feedback_sequence", report["reasons"])
            self.assertGreater(report["unmatched_presented"], 0)
            self.assertEqual(report["intervals_by_size"]["unknown"]["count"],
                             report["positive_intervals"])

    def test_legacy_feedback_and_conflicting_refresh_are_unverified(self):
        report = analyze([START, sample(1, 0), sample(2, STALL_NS)], 60)
        self.assertIn("feedback_pairing_unverified", report["reasons"])
        self.assertIn("check_fixed_refresh_rate", report["reasons"])
        self.assertIsNone(report["unmatched_presented"])
        self.assertIsNone(report["resize_pacing"])

    def test_equal_counts_do_not_prove_feedback_belongs_to_a_submitted_frame(self):
        trace = [START, sample(1, 0, pulse=101), sample(2, 1800 * SECOND, pulse=102)]
        for i in (1, 2):
            trace.append(f"presenter time_ns={i} pulse={i} present width=320 height=200 "
                         f"result=0 wsi_ns=1 ordinal={i}\n")
        report = analyze(trace, 60, "physical", "interaction", {"visible_intervals_s": [[0, 1800]]})
        self.assertEqual(report["unmatched_presented"], 2)
        self.assertIn("feedback_can_include_bufferless_commits", report["reasons"])
        self.assertIn("stalls_need_attribution", report["reasons"])
        self.assertFalse(report["diagnostic_eligible"])

    def test_retry_is_not_a_known_timeout(self):
        report = analyze([START, "main time_ns=1 pulse=1 present result=1 wsi_ns=2 ordinal=1\n",
                          "main time_ns=2 pulse=2 present result=2 wsi_ns=2 ordinal=2\n"], 60)
        self.assertEqual(report["present_retries"], 1)
        self.assertEqual(report["present_outdated"], 1)
        self.assertIsNone(report["present_timeouts"])
        self.assertIn("check_present_results", report["reasons"])

    def test_submissions_exclude_failures_and_presentation_feedback(self):
        stamps = []
        report = analyze([
            START, sample(1, 10, arrival=20),
            "main time_ns=30 pulse=1 present result=9 wsi_ns=1 ordinal=2\n",
            "presenter time_ns=40 pulse=2 present wsi_ns=1 ordinal=1 result=0\n",
        ], 60, submitted_ns=stamps)
        self.assertEqual(stamps, [40])
        self.assertEqual(report["present_results"], {9: 1, 0: 1})
        self.assertIsNone(report["slowest_submission"])

    def test_slowest_submission_uses_client_time_and_only_the_ending_present(self):
        stamps = []
        report = analyze([
            START,
            "main time_ns=1000000 pulse=3 present result=0 wsi_ns=700000 ordinal=1\n",
            "main time_ns=80000000 pulse=4 present result=1 wsi_ns=50000000 ordinal=2\n",
            "main time_ns=110000000 pulse=5 present result=0 wsi_ns=200000 ordinal=3\n",
            sample(4, 13 * SECOND, arrival=120000000, pulse=4),
            "presenter time_ns=20000000 pulse=6 present result=0 wsi_ns=500000 ordinal=1\n",
            "presenter time_ns=100000000 pulse=4 present result=0 acquire_ns=1700000 "
            "record_ns=4200000 submit_ns=1200000 present_ns=8900000 wsi_ns=8600000 "
            "thread_cpu_ns=40000 surface_lock_ns=140 queue_lock_ns=92 host_record_ns=210000 ordinal=2\n",
        ], 60, submitted_ns=stamps)
        self.assertEqual(stamps, [1000000, 20000000, 100000000, 110000000])
        self.assertEqual(report["wsi_ms"]["maximum"], 50)
        self.assertEqual(report["slowest_submission"], {
            "gap_ms": 80, "previous_time_ns": 20000000, "previous_writer": "presenter",
            "previous_pulse": 6, "time_ns": 100000000, "writer": "presenter", "pulse": 4,
            "acquire_ms": 1.7, "record_ms": 4.2, "submit_ms": 1.2, "present_ms": 8.9,
            "wsi_ms": 8.6, "thread_cpu_ms": 0.04, "surface_lock_ms": 0.00014,
            "queue_lock_ms": 0.000092, "host_record_ms": 0.21,
        })

    def test_legacy_submission_does_not_guess_missing_stages_or_pulses(self):
        report = analyze([
            START, "main time_ns=6000000 pulse=0 present result=0 thread_cpu_ns=-1 record_ns=0\n",
            "presenter time_ns=1000000 pulse=12 present result=0 wsi_ns=-1\n",
        ], 60)
        slowest = report["slowest_submission"]
        self.assertEqual(slowest["gap_ms"], 5)
        self.assertEqual(slowest["previous_writer"], "presenter")
        self.assertEqual(slowest["writer"], "main")
        self.assertEqual(slowest["record_ms"], 0)
        for key in ("pulse", "wsi_ms", "thread_cpu_ms", "host_record_ms", "queue_lock_ms", "acquire_ms"):
            self.assertIsNone(slowest[key])
        self.assertIsNone(report["wsi_ms"]["maximum"])

    def test_simultaneous_successes_do_not_determine_unique_endpoints(self):
        trace = [START]
        for timestamp in (3, 9000003):
            for pulse, writer in enumerate(("presenter", "main"), 1):
                trace.append(f"{writer} time_ns={timestamp} pulse={pulse} present result=0 wsi_ns={pulse}\n")
        self.assertIsNone(analyze(trace[:3], 60)["slowest_submission"])
        slowest = analyze(trace, 60)["slowest_submission"]
        self.assertEqual(slowest["gap_ms"], 9)
        for key in ("previous_writer", "previous_pulse", "writer", "pulse", "wsi_ms"):
            self.assertIsNone(slowest[key])

    def test_drag_sweeps_both_axes_without_repeating_the_turns(self):
        sizes = [wayland.drag_size(i) for i in range(289)]
        self.assertEqual(sizes[:145], sizes[144:])
        self.assertEqual(sizes[:73], list(reversed(sizes[72:145])))
        self.assertEqual(sizes[0], (640, 400))
        self.assertEqual(sizes[72], (1072, 688))
        for (w, h), (x, y) in zip(sizes, sizes[1:]):
            self.assertEqual((abs(w - x), abs(h - y)), (6, 4))

    def test_interaction_requires_real_submissions_but_allows_coalescing(self):
        for workload in ("interaction", "drag"):
            for matches in (0, 1, 2):
                with self.subTest(workload=workload, matches=matches):
                    self.check_resize_workload(workload, matches)

    def check_resize_workload(self, workload, matches):
        out = Path(self.enterContext(tempfile.TemporaryDirectory()))
        args = SimpleNamespace(output=out, seconds=6, workload=workload)
        summary = {"started_ns": 0, "verified_resizes": 4}
        trace = [START]
        for i in range(1, 6):
            if i <= matches:
                trace.append(f"main time_ns={i * SECOND - 1} pulse={i - 1} resize "
                             f"generation={i} width={i} height=10 ordinal={i}\n")
            trace.append(f"presenter time_ns={i * SECOND} pulse={i} present result=0 "
                         f"generation={i} width={i} height=10 ordinal={i}\n")
        (out / "pace.log").write_text("".join(trace))
        if matches < 2:
            with self.assertRaisesRegex(RuntimeError, "insufficient submitted resize"):
                wayland.analyze(args, summary)
        else:
            wayland.analyze(args, summary)
            self.assertEqual(summary["resize_latency"]["matched"], matches)
            self.assertIsNone(summary["resize_pacing"])
            report = json.loads((out / "analysis.json").read_text())
            self.assertEqual("workload_not_qualified" in report["reasons"], workload == "drag")

    def test_headless_soak_without_feedback(self):
        out = Path(self.enterContext(tempfile.TemporaryDirectory()))
        args = SimpleNamespace(output=out, seconds=30, workload="continuous")
        summary = {"started_ns": 5 * SECOND}
        (out / "pace.log").write_text(START + "".join(
            f"presenter time_ns={t * SECOND} pulse={i} present result=0 wsi_ns=1 ordinal={i}\n"
            for i, t in enumerate((6, 14, 21), 1)
        ))
        wayland.analyze(args, summary)
        self.assertEqual(summary["successful_submissions"], 3)
        self.assertEqual(summary["submission_span_s"], 15)
        self.assertEqual(summary["slowest_submission"]["gap_ms"], 8000)
        self.assertIsNone(summary["resize_latency"])
        self.assertIsNone(summary["resize_pacing"])
        self.assertEqual(summary["observed_submission_stalls"], 0)
        self.assertEqual(summary["longest_submission_gap_s"], 14)  # Last submission to end.
        report = json.loads((out / "analysis.json").read_text())
        self.assertEqual(report["present_results"], {"0": 3})
        self.assertIsNone(report["submissions_missing_feedback"])
        self.assertFalse(report["diagnostic_eligible"])

    def test_watchdog_stall_cannot_pass_a_headless_soak(self):
        out = Path(self.enterContext(tempfile.TemporaryDirectory()))
        args = SimpleNamespace(output=out, seconds=6, workload="continuous")
        summary = {"started_ns": 0}
        (out / "pace.log").write_text(
            START + "presenter time_ns=1000000000 pulse=1 present result=0 ordinal=1\n"
            "main time_ns=3000000000 pulse=2 submission_stall limit_ms=2000 ordinal=1\n"
            "presenter time_ns=5000000000 pulse=2 present result=0 ordinal=2\n")
        with self.assertRaisesRegex(RuntimeError, "submission stall"):
            wayland.analyze(args, summary)
        self.assertEqual(summary["observed_submission_stalls"], 1)

    def test_missing_feedback_between_displayed_frames(self):
        # Unfinished requests at the capture boundaries cannot establish a
        # gap. A compositor discard is a terminal report, too.
        for terminal, missing in (("", 1), ("main time_ns=3 pulse=3 discarded feedback=3 ordinal=7\n", 0)):
            trace = [START, *requests(1, 2, 3, 4, 5), sample(6, 2, pulse=2)]
            if terminal:
                trace.append(terminal)
            trace.append(sample(len(trace), 4, pulse=4))
            trace.extend(f"presenter time_ns={i} pulse={i} present width=5 height=4 "
                         f"result=0 ordinal={i}\n" for i in range(1, 6))
            report = analyze(trace, 20, "physical", "interaction")
            self.assertEqual(report["unmatched_presented"], 0)
            self.assertEqual(report["submissions_missing_feedback"], missing)
            self.assertEqual("missing_submission_feedback" in report["reasons"], bool(missing))

    def test_arrival_order_and_duration_are_independent_of_display_time(self):
        trace = [START, *requests(1, 2, 3), sample(4, 0, arrival=0, pulse=1),
                 sample(5, 900 * SECOND, arrival=1801 * SECOND, pulse=2),
                 sample(6, 1800 * SECOND, arrival=1800 * SECOND, pulse=3)]
        report = analyze(trace, 20, "physical", "interaction", {"visible_intervals_s": [[0, 1800]]})
        self.assertIn("unreliable_feedback_arrivals", report["reasons"])
        trace[5] = sample(5, 900 * SECOND, arrival=900 * SECOND, pulse=2)
        trace[6] = sample(6, 1800 * SECOND, arrival=1800 * SECOND - 1, pulse=3)
        self.assertIn("under_30_minutes", analyze(trace, 20)["reasons"])

    def test_thresholds_and_clock_domains(self):
        data = [START, sample(1, 1, arrival=0), sample(2, STALL_NS + 1, arrival=1),
                sample(3, 2 * STALL_NS + 2, arrival=2)]
        report = analyze(data, 60, "physical", "continuous")
        self.assertEqual(report["periods_over_50ms"], 1)
        self.assertEqual(report["intervals_ms"]["maximum"], 50.000001)
        self.assertIn("p999_missing_or_over_limit", report["reasons"])
        self.assertIn("stalls_need_attribution", report["reasons"])
        self.assertEqual(report["visibility"], "unknown")
        self.assertFalse(report["diagnostic_eligible"])

    def test_hardware_intervals_do_not_bridge_estimates(self):
        data = [START, sample(1, 10), sample(2, 20, 1), sample(3, 30, 4),
                sample(4, 40, 2), sample(5, 50, 6), sample(6, 60, 15)]
        report = analyze(data, 60)
        self.assertEqual(report["flag_counts"]["hw_completion"], 4)
        self.assertEqual(report["flag_counts"]["hw_clock"], 4)
        self.assertEqual(report["hardware_timed_intervals"], 1)
        self.assertIn("independent_flip_evidence_needed", report["reasons"])

    def test_missing_ordinals_are_per_writer(self):
        report = analyze([
            START, sample(1, 0), "presenter time_ns=1 pulse=0 acquire begin=1 ordinal=1\n",
            sample(4, 20), sample(4, 20), sample(5, 10),
        ], 60)
        self.assertEqual(report["streams"]["main"]["missing_ordinals"], 2)
        self.assertEqual(report["streams"]["main"]["out_of_order"], 1)
        self.assertEqual(report["streams"]["presenter"]["missing_ordinals"], 0)
        self.assertEqual(report["nonmonotonic"], 2)
        self.assertEqual(report["positive_intervals"], 1)
        self.assertIn("incomplete_trace", report["reasons"])

    def test_shutdown_counts_include_overwritten_timeouts(self):
        report = analyze([
            START, "# main overwritten=1 callback_timeouts=3\n",
            "# main live_samples=5 live_dropped=2\n",
            "main time_ns=2 pulse=1 timeout poll_ms=100\n",
            "main time_ns=4 pulse=2 present result=9 wsi_ns=0\n",
        ], 60)
        self.assertEqual(report["callback_timeouts"], 3)
        self.assertEqual(report["present_timeouts"], 1)
        self.assertIsNone(report["intervals_ms"]["p99"])
        self.assertIn("incomplete_trace", report["reasons"])

    def test_submission_stalls_are_separate_from_callback_timeouts(self):
        event = "main time_ns=2000000000 pulse=1 submission_stall limit_ms=2000 ordinal=1\n"
        for count in (0, 1, 3):
            with self.subTest(count=count):
                summary = [f"# main submission_stalls={count}\n"] if count else []
                report = analyze([START, *summary, event], 60)
                self.assertEqual(report["observed_submission_stalls"], max(count, 1))
                self.assertIn("review_submission_stalls", report["reasons"])
                self.assertEqual(report["callback_timeouts"], 0)
                self.assertNotIn("review_callback_timeouts", report["reasons"])

    def test_hidden_periods_remain_in_raw_intervals(self):
        report = analyze([
            START, sample(1, 11 * SECOND, arrival=0),
            "main time_ns=1000000000 pulse=1 timeout poll_ms=100 ordinal=2\n",
            sample(3, 14 * SECOND, arrival=3 * SECOND),
        ], 60, "headless", "exercise", {"hidden_intervals_s": [[1, 2]]})
        self.assertEqual(report["timeouts_while_hidden"], 1)
        self.assertEqual(report["feedback_after_return_ms"], [1000])
        self.assertEqual(report["periods_over_50ms"], 1)
        self.assertEqual(report["visibility"], "hidden_overlap")
        self.assertNotIn("stalls_need_attribution", report["reasons"])
        self.assertFalse(report["diagnostic_eligible"])

    def test_one_clean_diagnostic_never_certifies_a_release(self):
        meta = {"visible_intervals_s": [[0, 1800]]}
        result = analyze(continuous(), 20, "physical", "continuous", meta)
        self.assertTrue(result["diagnostic_eligible"], result["reasons"])
        self.assertEqual(result["release_gate"], "not_evaluated")
        result = analyze(continuous(), 20, "headless", "continuous", meta)
        self.assertFalse(result["diagnostic_eligible"])
        self.assertIn("physical_output_unconfirmed", result["reasons"])

    def test_unpaired_submission_blocks_otherwise_eligible_trace(self):
        result = analyze(continuous(unpaired=True), 20, "physical", "continuous",
                         {"visible_intervals_s": [[0, 1800]]})
        self.assertFalse(result["diagnostic_eligible"])
        self.assertEqual(result["reasons"], ["missing_submission_feedback"])

    def test_malformed_record_or_rate(self):
        for lines, hz in [(["junk"], 60), ([START, "bad\n"], 60), ([START], float("nan"))]:
            with self.assertRaises(ValueError):
                analyze(lines, hz)

    def test_compressed_short_capture_fails_strict_mode(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "short.trace.gz"
            with gzip.open(path, "wt") as stream:
                stream.write(START + sample(1, 0) + sample(2, STALL_NS))
            run = subprocess.run(
                [sys.executable, "-B", PROBES / "analyze_wayland_pace.py",
                 str(path), "--hz", "20", "--output", "physical", "--require-eligible"],
                capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(run.returncode, 1, run.stderr)
            self.assertIn("under_30_minutes", json.loads(run.stdout)["reasons"])


if __name__ == "__main__":
    unittest.main()
