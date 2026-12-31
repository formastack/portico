#!/usr/bin/env python3
"""Report one Portico Wayland v1 diagnostic capture. Never certify a release."""

import argparse
from collections import Counter
import gzip
from itertools import pairwise
import json
import math
from pathlib import Path
import sys

SECOND = 1_000_000_000
STALL_NS = 50_000_000
MIN_SPAN_NS = 30 * 60 * SECOND
HEADER = "# portico Wayland pacing v1 presentation_clock_id="
# wp_presentation_feedback.kind, independent bits.
KINDS = {"vsync": 1, "hw_clock": 2, "hw_completion": 4, "zero_copy": 8}
HARDWARE_TIMING = KINDS["hw_clock"] | KINDS["hw_completion"]
EVENTS = {"request", "callback", "timeout", "paint", "acquire", "present",
          "presented", "discarded", "decision", "submission_stall", "resize"}
PRESENT_TIMINGS = ("acquire", "record", "submit", "present", "wsi", "thread_cpu",
                   "surface_lock", "queue_lock", "host_record")


def statistics_ns(values):
    """Nearest rank, with no interpolation or trimming."""
    ordered = sorted(values)
    n = len(ordered)
    return {
        name: ordered[(n * per_mille - 1) // 1000] if n else None
        for name, per_mille in (("p50", 500), ("p99", 990), ("p999", 999), ("maximum", 1000))
    }


def millis(stats):
    return {key: None if value is None else value / 1_000_000 for key, value in stats.items()}


def ranges_ns(metadata, key):
    """Visibility observations use client monotonic time, not the presentation clock."""
    result = []
    for start, end in metadata.get(key, []):
        if not (0 <= start < end and math.isfinite(end)):
            raise ValueError(f"invalid {key} range")
        result.append((round(start * SECOND), round(end * SECOND)))
    return result


def read_events(lines, report):
    header = next(lines, "")
    if not header.startswith(HEADER):
        raise ValueError("expected a Portico Wayland pacing v1 header")
    report["presentation_clock_id"] = int(header[len(HEADER):])
    streams = report["streams"] = {}
    for number, line in enumerate(lines, 2):
        parts = line.split()
        try:
            summary = parts[0] == "#"
            name = parts[1] if summary else parts[0]
            if name not in ("main", "presenter"):
                raise ValueError("unknown stream or repeated trace header")
            stream = streams.setdefault(name, {
                "events": 0, "last_ordinal": 0, "missing_ordinals": 0,
                "out_of_order": 0, "unnumbered": 0,
            })
            if summary:
                for field in parts[2:]:
                    key, value = field.split("=")
                    if key not in ("overwritten", "callback_timeouts", "submission_stalls",
                                   "live_samples", "live_dropped"):
                        raise ValueError("unknown shutdown counter")
                    stream[key] = int(value)
                continue
            event = parts[3]
            if event not in EVENTS:
                raise ValueError(f"unknown event {event}")
            fields = dict(part.split("=") for part in parts[1:3] + parts[4:])
            now = int(fields["time_ns"])
            stream["events"] += 1
            if "ordinal" in fields:
                ordinal = int(fields["ordinal"])
                previous = stream["last_ordinal"]
                stream["missing_ordinals"] += max(ordinal - previous - 1, 0)
                stream["out_of_order"] += int(ordinal <= previous)
                stream["last_ordinal"] = ordinal
            else:
                stream["unnumbered"] += 1
        except (IndexError, KeyError, ValueError) as error:
            raise ValueError(f"malformed trace line {number}: {error}") from error
        yield event, now, name, fields


def measurement(fields, key):
    # Legacy records lack some fields. A failed CPU clock read is -1.
    value = fields.get(key, "")
    return int(value) if value.isdecimal() else None


def slowest_submission(submissions):
    """Longest observed gap on the client clock, with the ending call's own timings.

    WSI, locks and CPU can overlap. They are not additive parts of the interval.
    Equal timestamps across writers cannot identify a unique endpoint.
    """
    def gap(i):
        return submissions[i][0] - submissions[i - 1][0]

    i = max(range(1, len(submissions)), key=gap, default=None)
    if i is None or not gap(i):
        return None
    before, previous_writer, previous_pulse, _ = submissions[i - 1]
    now, writer, pulse, timings = submissions[i]
    if i >= 2 and submissions[i - 2][0] == before:
        previous_writer = previous_pulse = None
    if i + 1 < len(submissions) and submissions[i + 1][0] == now:
        writer = pulse = None
        timings = (None,) * len(PRESENT_TIMINGS)
    return {
        "gap_ms": gap(i) / 1_000_000,
        "previous_time_ns": before, "previous_writer": previous_writer, "previous_pulse": previous_pulse,
        "time_ns": now, "writer": writer, "pulse": pulse,
        **millis({f"{key}_ms": ns for key, ns in zip(PRESENT_TIMINGS, timings, strict=True)}),
    }


def submissions_missing_feedback(submissions, presented, completed, sizes):
    """Count successful submissions with no terminal feedback inside the measured run.

    Bound the interval on the client clock by the first and last submissions
    matched to displayed frames. A trace may start or stop with work in flight.
    Discards complete a request without producing a presentation timestamp.
    """
    displayed = {pulse for pulse in presented if sizes.get(pulse)}
    if len(displayed) < 2:
        return None
    first = next(t for t, _, pulse, _ in submissions if pulse in displayed)
    last = next(t for t, _, pulse, _ in reversed(submissions) if pulse in displayed)
    return sum(completed.get(pulse) is None or not sizes.get(pulse)
               for t, _, pulse, _ in submissions if first <= t <= last)


def first_present_by_generation(first, end, fields):
    # Shutdown dumps can put the entire presenter stream after the main
    # stream. Do not break ties by writer order or substitute a later call.
    generation = measurement(fields, "generation")
    if not generation:
        return
    previous = first.get(generation)
    if not previous or end < previous[0]:
        first[generation] = (end, fields)
    elif end == previous[0]:
        first[generation] = (end, None)


def matched_resizes(resizes, first):
    """Join a configure to its first successful present on the client clock.

    The resize pulse belongs to an earlier frame. Logical dimensions need
    not equal buffer pixels. Only the configure generation identifies it.
    """
    for generation, start in resizes.items():
        end, fields = first.get(generation, (None, None))
        if fields and start is not None and 0 <= start <= end:
            yield start, end, fields


def resize_latency(count, matches, requests):
    if not count:
        return None
    stages = ("acquire", "resize", "record", "submit", "wsi")
    samples = {key: [] for key in ("configure_to_request", "request_to_present",
                                   "configure_to_present", *stages)}
    cropped = known_extent = 0
    for start, end, fields in matches:
        samples["configure_to_present"].append(end - start)
        pulse = int(fields["pulse"])
        requested = requests.get(pulse) if pulse > 0 else None
        if requested is not None and start <= requested <= end:
            samples["configure_to_request"].append(requested - start)
            samples["request_to_present"].append(end - requested)
        for key in stages:
            ns = measurement(fields, f"{key}_ns")
            if ns is not None:
                samples[key].append(ns)
        width, height = measurement(fields, "width"), measurement(fields, "height")
        bw, bh = measurement(fields, "backing_width"), measurement(fields, "backing_height")
        if width and height and bw and bh and bw >= width and bh >= height:
            known_extent += 1
            cropped += int(bw > width or bh > height)

    matched = len(samples["configure_to_present"])
    # Resize is measured inside acquire. Zero indicates no resize call.
    result = {"count": count, "matched": matched, "unmatched": count - matched,
              "cropped": cropped, "cropped_unknown": count - known_extent,
              "recreated": sum(ns > 0 for ns in samples["resize"]),
              "recreated_unknown": count - len(samples["resize"])}
    for key, values in samples.items():
        result[f"{key}_ms"] = {"count": len(values), "unknown": count - len(values),
                               **millis(statistics_ns(values))}
    return result


def intervals_by_size(intervals, pulses, sizes, limit):
    """Join after both writers finish. A feedback can precede its present record."""
    groups = {"unchanged": [], "resized": [], "unknown": []}
    changes = []
    for delta, (before, after) in zip(intervals, pulses, strict=True):
        a, b = sizes.get(before), sizes.get(after)
        if a is None or b is None or before == after:
            groups["unknown"].append(delta)
        elif a != b:
            groups["resized"].append(delta)
            changes.append((delta, before, after))
        else:
            groups["unchanged"].append(delta)
    return {name: {"count": len(values), "intervals_ms": millis(statistics_ns(values)),
                   "over_1_5_periods": sum(t > limit for t in values),
                   "periods_over_50ms": sum(t > STALL_NS for t in values)}
            for name, values in groups.items()}, changes


def resize_pacing(changes, matches, received, limit):
    """Only classify the display interval on the presentation clock.

    Signed offsets use client receipt times, even when feedback precedes
    the WSI return. A discarded first present cannot stand in for a later one.
    """
    if not changes:
        return None
    # The size join already rejects duplicate present or feedback pulses.
    by_pulse = {int(fields["pulse"]): (start, end, measurement(fields, "resize_ns"))
                for start, end, fields in matches}
    groups = {"recreated": [], "not_recreated": [], "unknown": []}
    unmatched = unmatched_slow = 0
    for delta, before, after in changes:
        match = by_pulse.get(after)
        previous, current = received.get(before), received.get(after)
        if match is None or previous is None or current is None:
            unmatched += 1
            unmatched_slow += int(delta > limit)
            continue
        start, end, resize_ns = match
        group = "unknown" if resize_ns is None else ("recreated" if resize_ns else "not_recreated")
        groups[group].append((delta, start - previous, end - previous, current - start))

    result = {"count": len(changes), "matched": len(changes) - unmatched,
              "unmatched": unmatched, "unmatched_over_1_5_periods": unmatched_slow}
    offsets = ("previous_feedback_to_configure_ms", "previous_feedback_to_present_ms",
               "configure_to_feedback_ms")
    for name, rows in groups.items():
        result[name] = {"count": len(rows), "over_1_5_periods": sum(row[0] > limit for row in rows)}
        for index, key in enumerate(offsets, 1):
            result[name][key] = millis(statistics_ns(row[index] for row in rows))
    return result


def analyze(lines, hz, output="unknown", workload="unknown", metadata=None, *, submitted_ns=None):
    """Optionally collect successful WSI submission times on the client's monotonic clock."""
    metadata = {} if metadata is None else metadata
    if not math.isfinite(hz) or hz <= 0 or not math.isfinite(2.5 * SECOND / hz):
        raise ValueError("fixed refresh rate must be finite and positive")
    visible = ranges_ns(metadata, "visible_intervals_s")
    hidden = ranges_ns(metadata, "hidden_intervals_s")
    report = {"hz": hz, "output": output, "workload": workload}
    events, flags, refresh, results = Counter(), Counter(), Counter(), Counter()
    intervals, hardware_intervals, arrivals, timeouts = [], [], [], []
    builds, wsi, submissions = [], [], []
    resizes, requests, first_presents = {}, {}, {}
    sizes, interval_pulses, feedback_pulses = {}, [], []
    pending, completed, conflicts = {}, {}, set()
    has_geometry = False
    previous_pulse = 0
    first = previous = None
    previous_flags = previous_sequence = 0
    nonmonotonic = sequence_jumps = duplicate_timestamps = 0
    for event, now, writer, fields in read_events(iter(lines), report):
        events[event] += 1
        # Requests and terminal events share the main writer. Wayland can
        # reuse an object ID after completion, even within the same trace.
        if event in ("request", "discarded", "presented"):
            pulse, feedback = int(fields["pulse"]), int(fields["feedback"])
            if writer != "main":
                conflicts.add(pulse)
            if event == "request":
                requests[pulse] = now if writer == "main" and pulse not in requests else None
                if pulse in pending or pulse in completed:
                    conflicts.add(pulse)
                pending[pulse] = feedback
            else:
                if pending.pop(pulse, None) != feedback or pulse <= 0 or feedback <= 0:
                    conflicts.add(pulse)
                completed[pulse] = now if writer == "main" and now >= 0 else None
        if event == "timeout":
            timeouts.append(now)
        elif event == "resize":
            generation = measurement(fields, "generation")
            if generation:
                resizes[generation] = now if writer == "main" and generation not in resizes else None
        elif event == "paint":
            builds.append(int(fields["build_ns"]))
        elif event == "present":
            result = int(fields["result"])
            results[result] += 1
            wsi_ns = measurement(fields, "wsi_ns")
            if wsi_ns is not None:
                wsi.append(wsi_ns)
            pulse = int(fields["pulse"])
            has_geometry |= "width" in fields or "height" in fields
            if pulse > 0:
                width, height = int(fields.get("width", 0)), int(fields.get("height", 0))
                # Never attribute a retry or ambiguous pulse to a particular buffer.
                if pulse in sizes:
                    requests[pulse] = None
                valid = result == 0 and pulse not in sizes and width > 0 and height > 0
                sizes[pulse] = (width, height) if valid else None
            if result == 0:
                timings = tuple(measurement(fields, f"{key}_ns") for key in PRESENT_TIMINGS)
                submissions.append((now, writer, pulse if pulse > 0 else None, timings))
                first_present_by_generation(first_presents, now, fields)
        elif event == "presented":
            feedback_pulses.append(pulse)
            sec, ns = int(fields["seconds"]), int(fields["nanoseconds"])
            mask, sequence = int(fields["flags"]), int(fields["sequence"])
            if not (sec >= 0 and 0 <= ns < SECOND and mask >= 0 and sequence >= 0):
                raise ValueError("invalid presentation timestamp, flags or sequence")
            stamp = sec * SECOND + ns
            arrivals.append(now)
            flags[mask] += 1
            period = int(fields["refresh_ns"])
            if period < 0:
                raise ValueError("negative presentation period")
            refresh[period] += 1
            if previous is None:
                first = stamp
            elif stamp <= previous:
                nonmonotonic += 1
                duplicate_timestamps += int(stamp == previous)
                # A late or duplicate report must not rebase the next interval.
                continue
            else:
                delta = stamp - previous
                intervals.append(delta)
                interval_pulses.append((previous_pulse, pulse))
                # Never bridge an estimated timestamp with two hardware samples.
                if previous_flags & mask & HARDWARE_TIMING == HARDWARE_TIMING:
                    hardware_intervals.append(delta)
            if sequence and previous_sequence and sequence > previous_sequence + 1:
                sequence_jumps += 1
            previous, previous_flags, previous_sequence = stamp, mask, sequence
            previous_pulse = pulse

    # Shutdown dumps group writers, while live traces interleave their records.
    submissions.sort(key=lambda item: item[0])
    if submitted_ns is not None:
        submitted_ns.extend(item[0] for item in submissions)
    report["slowest_submission"] = slowest_submission(submissions)
    matches = list(matched_resizes(resizes, first_presents))
    report["resize_latency"] = resize_latency(events["resize"], matches, requests)
    for pulse in conflicts:
        sizes.pop(pulse, None)
    missing = submissions_missing_feedback(submissions, feedback_pulses, completed, sizes)
    del submissions, requests, resizes, first_presents
    streams = report["streams"]
    span = previous - first if first is not None else 0
    arrivals_backwards = any(b < a for a, b in pairwise(arrivals))
    covered = bool(arrivals) and not arrivals_backwards and any(
        start <= arrivals[0] <= arrivals[-1] <= end for start, end in visible
    )
    hidden_overlap = bool(arrivals) and any(
        start <= arrivals[-1] and arrivals[0] < end for start, end in hidden
    )
    stats = statistics_ns(intervals)
    # Legacy v1 samples omit geometry and always log pulse zero on feedback.
    unmatched = (sum(sizes.get(pulse) is None for pulse in feedback_pulses)
                 if has_geometry else None)
    thresholds = {"p99": 1.5 * SECOND / hz, "p999": 2.5 * SECOND / hz}
    by_size, changes = intervals_by_size(intervals, interval_pulses, sizes, thresholds["p99"])
    stalls = sum(delta > STALL_NS for delta in intervals)
    report.update({
        "events": events,
        "feedback_span_s": span / SECOND,
        "feedback_flags": flags,
        "flag_counts": {
            name: sum(n for mask, n in flags.items() if mask & bit)
            for name, bit in KINDS.items()
        },
        "feedback_refresh_ns": refresh,
        "refresh_sequence_jumps": sequence_jumps,
        "nonmonotonic": nonmonotonic,
        "duplicate_timestamps": duplicate_timestamps,
        "unmatched_presented": unmatched,
        "submissions_missing_feedback": missing,
        "invalid_feedback_pulses": len(conflicts) if has_geometry else None,
        "positive_intervals": len(intervals),
        "intervals_ms": millis(stats),
        "intervals_by_size": by_size,
        "resize_pacing": resize_pacing(changes, matches, completed, thresholds["p99"]),
        "hardware_timed_intervals": len(hardware_intervals),
        "hardware_timed_ms": millis(statistics_ns(hardware_intervals)),
        "periods_over_50ms": stalls,
        "fixed_refresh_thresholds_ms": millis(thresholds),
        "paint_build_ms": millis(statistics_ns(builds)),
        "wsi_ms": millis(statistics_ns(wsi)),
        "present_results": results,
        "present_retries": results[1],  # PORTICO_WINDOW_RETRY
        "present_outdated": results[2],  # PORTICO_WINDOW_OUTDATED
        # Older traces carried an explicit timeout (9). A Portico retry
        # doesn't distinguish a timeout from a renderer requesting a retry.
        "present_timeouts": None if results[1] else results[9],
        "callback_timeouts": max(len(timeouts), streams.get("main", {}).get("callback_timeouts", 0)),
        # Early v1 writers reported submission stalls only on stderr.
        "observed_submission_stalls": max(events["submission_stall"],
                                          streams.get("main", {}).get("submission_stalls", 0)),
        "timeouts_while_hidden": sum(
            any(start <= t < end for start, end in hidden) for t in timeouts
        ) if hidden else None,
        "feedback_after_return_ms": [
            next(((t - end) / 1_000_000 for t in arrivals if t >= end), None)
            for _, end in hidden
        ],
        "visibility": (
            "hidden_overlap" if hidden_overlap else "reported_visible" if covered else "unknown"
        ),
    })

    # A trace can support a single fixed-rate measurement. It cannot replace
    # a diagnostics-off baseline, a second workload or independent flip evidence.
    reasons = []
    if output != "physical":
        reasons.append("physical_output_unconfirmed")
    if workload not in ("continuous", "interaction"):
        reasons.append("workload_not_qualified")
    if not covered or hidden_overlap:
        reasons.append("continuous_visibility_unconfirmed")
    if span < MIN_SPAN_NS or not arrivals or arrivals[-1] - arrivals[0] < MIN_SPAN_NS:
        reasons.append("under_30_minutes")
    if arrivals_backwards:
        reasons.append("unreliable_feedback_arrivals")
    if nonmonotonic or report["presentation_clock_id"] < 0:
        reasons.append("unreliable_presentation_clock")
    if len(hardware_intervals) != len(intervals) or not hardware_intervals:
        reasons.append("independent_flip_evidence_needed")
    if any(s["missing_ordinals"] or s["out_of_order"] or s.get("overwritten")
           or s.get("live_dropped") or (s["unnumbered"] and "overwritten" not in s)
           for s in streams.values()):
        reasons.append("incomplete_trace")
    if unmatched is None:
        reasons.append("feedback_pairing_unverified")
    if conflicts and has_geometry:
        reasons.append("invalid_feedback_sequence")
    if missing:
        reasons.append("missing_submission_feedback")
    if unmatched or results[0] < len(arrivals):
        reasons.append("feedback_can_include_bufferless_commits")
    # A zero interval is unknown. Compare nominal whole-Hz rates so a
    # 59.94 Hz mode can be recorded as 60 Hz without understating stalls.
    if any(ns and round(SECOND / ns) != round(hz) for ns in refresh):
        reasons.append("check_fixed_refresh_rate")
    if not results[0] or any(code != 0 for code in results):
        reasons.append("check_present_results")
    if report["callback_timeouts"]:
        reasons.append("review_callback_timeouts")
    if report["observed_submission_stalls"]:
        reasons.append("review_submission_stalls")
    if workload == "continuous":
        for key, limit in thresholds.items():
            if stats[key] is None or stats[key] > limit:
                reasons.append(f"{key}_missing_or_over_limit")
    if stalls and workload in ("continuous", "interaction", "drag"):
        reasons.append("stalls_need_attribution")
    report["diagnostic_eligible"] = not reasons
    report["reasons"] = reasons
    report["release_gate"] = "not_evaluated"
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="plain or gzip-compressed live or shutdown trace")
    parser.add_argument("--hz", type=float, required=True, help="fixed output refresh rate")
    parser.add_argument("--output", choices=["unknown", "headless", "physical"], default="unknown")
    parser.add_argument("--workload", choices=["unknown", "continuous", "interaction", "exercise", "drag"],
                        default="unknown")
    parser.add_argument("--metadata", type=Path, help="JSON with client monotonic visibility ranges")
    parser.add_argument("--require-eligible", action="store_true",
                        help="exit 1 unless this diagnostic meets the single-run checks")
    args = parser.parse_args()
    try:
        metadata = json.loads(args.metadata.read_text()) if args.metadata else {}
        if not isinstance(metadata, dict):
            raise ValueError("expected a metadata object")
        opener = gzip.open if args.trace.suffix == ".gz" else open
        with opener(args.trace, "rt", encoding="utf-8") as trace:
            result = analyze(trace, args.hz, args.output, args.workload, metadata)
    except (OSError, EOFError, OverflowError, TypeError, ValueError, KeyError) as error:
        parser.error(str(error))
    print(json.dumps(result, indent=2, allow_nan=False))
    return int(args.require_eligible and not result["diagnostic_eligible"])


if __name__ == "__main__":
    sys.exit(main())
