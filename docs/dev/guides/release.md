# Portico release checks

Record both source revisions. Use the [test procedure](testing.md), then
stage both SDKs in a matching prefix with
`bash tools/ci/check-installed-prefix.sh build ../optics/build`.
Test a clean application using only the installed headers and libraries.
Include user-visible changes in the [changelog](../../../CHANGELOG.md).

## Manual Pre-Release Smoke Run

Run the [native examples](../../how-to/run-and-explore-examples.md).
Check resize, input, focus, appearance changes, text composition and closing.
Exercise the safe Rust example with dynamic and static linking.

### Android device qualification

Follow the [device procedure](android-qualification.md). Record the Portico
and Optics revisions, hardware and driver versions with the report.

### Enable the Android release check

The Optics release gate consumes evidence from the private controller.
Follow the source release procedure in the Optics checkout. Keep private
device runners and signing credentials outside public CI.

### Metal 4 status

macOS CI is disabled. Do not claim device conformance without hardware evidence.

## Wayland stability in CI

The [Wayland soak workflow](../../../.github/workflows/ci-wayland-soak.yml)
runs two 30-minute workloads in parallel on isolated Ubuntu runners.
Both run `default_theme --pace-label` with Sway, Lavapipe and synchronization
validation. One continuously updates a small label. The other also resizes
the window and moves the pointer. The 60-second option checks the harness.

The workflow runs independently of push and pull request checks. Keep the
run URL and downloaded reports with the release evidence. Each artifact
includes the workload, revision, client logs and pacing data. A failed
build may produce only a summary. Headless timings describe software
rendering. They cannot qualify a physical display.

## Wayland Hardware Qualification

Use the candidate build and one real downstream application on each
compositor, GPU, and driver combination in the supported deployment. On
fixed-refresh outputs, run 30 minutes each of visible continuous small-region
updates and the application's normal interaction workload. Record the exact
builds, output refresh, scale, power mode, workload, window visibility,
presented intervals, and callback timeouts. Track actual display flips
separately when the compositor reports estimated presentation timestamps.

For a workload expected to update every refresh period `T`, require a P99
interval at or below `1.5T`, a P99.9 at or below `2.5T`, and zero
application-caused stalls above 50 ms. Exercise resize, display scale changes,
occlusion and resume separately so their intervals remain visible in the
results. Verify recovery from acquire timeouts and that permanent frame
errors return a failure to the host. Run the same workload with the Khronos
validation layer and synchronization validation enabled in a separate run.

Use `PORTICO_TRACE_PACE=1` for a bounded [pacing capture](local-dev.md#capturing-frames)
when investigating a missed threshold. Keep baseline results from a run with
diagnostics off, and use a reference client on the same compositor and output
to reproduce compositor-owned timing failures.
