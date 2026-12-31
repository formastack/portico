# Portico release checks

Use the primary Portico checkout with the committed graphics lockfile.
The [checkout action](../../../.github/actions/checkout-optics/action.yml)
selects the native SDK from the same pins as Cargo. Verify the candidate pair before
building and record both revisions.

```sh
set -eu
revision=$(python3 tools/optics_revision.py --locked)
test "$(git -C ../optics rev-parse HEAD)" = "$revision"
test -z "$(git status --porcelain)"
test -z "$(git -C ../optics status --porcelain)"
git rev-parse HEAD
echo "$revision"
```

When updating Optics, make the intended commit available to downstream
builders first. Squashing or rebasing changes its identity. Change the
Git revisions and exact versions in
`crates/Cargo.toml`, the native pin in `meson.build` and the graphics
lockfile together. Update the root lockfile only for platform changes.
Use the [test procedure](testing.md), then
stage both SDKs in a matching prefix with
`bash tools/ci/check-installed-prefix.sh build ../optics/build`.
On Linux, run the [external Rust application check](testing.md#rust-workspace)
with the same builds and the committed lockfile. It verifies the installed
SDKs independently of local Cargo patches.
Include user-visible changes in the [changelog](../../../CHANGELOG.md).

## Source publication

Run the pull request checks and the Wayland workloads below. After the
squash merge, require successful Linux and cross-platform workflows on
the exact main commit. Use the `portico-source` artifact from that main
[CI run](../../../.github/workflows/ci.yml). The standalone platform job
builds and tests from the extracted archive. The archive includes both
lockfiles. Install the pinned Optics SDK separately for graphics builds.

Check the commit and the archive before creating a signed, annotated
`vX.Y.Z` tag. From the checkout, with the downloaded files in `$assets`,
run the following checks using the release version as `$version`.

```sh
set -eu
name="portico-$version"
(cd "$assets" && sha256sum -c "$name.tar.gz.sha256sum")
gzip -dc "$assets/$name.tar.gz" > "$assets/$name.tar"
test "$(git get-tar-commit-id < "$assets/$name.tar")" = "$(git rev-parse HEAD)"
git -c tar.umask=0002 archive --format=tar --prefix="$name/" HEAD |
  cmp - "$assets/$name.tar"
```

Attach the tested gzip file and its checksum to the GitHub release.
Verify both downloads and the tag target after publication. Record
device and platform limits with the release notes.

## Manual Pre-Release Smoke Run

Run the [native examples](../../how-to/run-and-explore-examples.md).
Check resize, input, focus, appearance changes, text composition and closing.
Exercise the safe Rust example with dynamic and static linking.

### Native services

Record each target and device combination separately. Use the
[platform table](../cross-platform.md) to identify the expected backends.
Run the standalone platform build and the paired application when shipping
both. Mark unavailable devices and skipped checks explicitly.

| Capability | Exercise on the intended deployment |
| --- | --- |
| Window and input | Confirm focus, text composition, resize and close in a visible session. Check that accepted work drains before shutdown. Follow the [Windows checks](testing.md#windows-verification) or the Wayland procedure below. |
| Drag and drop | Copy text to another window with an editor focused. Check a single positioned drop and no paste. A move-only source must fail against a copy-only destination. Use a separate destination that supports moves and verify one MOVE completion. Repeat on the same window. |
| PCM playback | Play a known signal at a safe level. Remove the active output, check routing or disconnection, then verify playback after recovery. Close and reopen a stream that reports `DISCONNECTED`. |
| Controllers | Attach two devices, hold a button, unplug one, then reconnect it. Check that the other controller remains usable and a new connection starts without stale button state. |
| Application data | Save a marker in the application data directory, clear only the test cache, restart and verify the marker. Keep schema migration tests in the consuming application. |

Cross-compilation, a virtual audio sink and simulated controller reports
cover the build and protocol contracts. Record physical output, device
hotplug and real display timing separately.

### Android device qualification

Follow the [device procedure](android-qualification.md). Record the Portico
and Optics revisions, hardware and driver versions with the report.

### Enable the Android release check

The Optics release gate consumes evidence from the private controller.
Follow the source release procedure in the Optics checkout. Keep private
device runners and signing credentials outside public CI.

### Metal 4 status

[macOS CI requires manual approval](testing.md#macos-verification-status).
Do not claim device conformance without hardware evidence.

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
rendering in the default job. They cannot qualify a physical display.

The headless check measures successful client submissions, so it can
run without compositor presentation feedback. An explicit two-second
submission stall fails the run even if the client recovers. Review callback
timeouts separately. Both interaction and drag require confirmed Sway
resizes and matching client submissions. Each count must reach at least
two or one per three requested seconds, whichever is greater. A timed
capture interrupted before its deadline fails even if the client exits
cleanly.

For local comparisons, run the same workload on a private headless output.
The default selects Lavapipe and Pixman regardless of inherited driver or
display settings. To use a local Vulkan driver and a GLES2 compositor,
pass the path to one ICD manifest before the output directory.

```sh
out=$(mktemp -d)
python3 -B tools/ci/wayland.py soak "$out/software" 60 interaction -- \
  ./build/examples/showcase/default_theme --pace-label
python3 -B tools/ci/wayland.py soak --vulkan-icd "$icd" "$out/gpu" 60 interaction -- \
  ./build/examples/showcase/default_theme --pace-label
```

Set `icd` to the manifest for the GPU under test. Check `vulkan_device`
in `soak.json` against the client log. Both commands use a virtual output.
Changing the driver also changes the compositor renderer, so the comparison
alone cannot isolate a driver fault. Review submission stalls, callback
timeouts and the [timing breakdown](local-dev.md#capturing-frames).
For resize comparisons keep the ICD, compositor, workload and validation
settings fixed within each pair. Check `resize_latency.matched` against
`verified_resizes`, then compare `configure_to_present_ms` with the
displayed intervals under `intervals_by_size.resized`. Keep unmatched
events and unchanged-size intervals in the evidence.

To test sustained changes on the same isolated display, replace
`interaction` with `drag` in either command. The harness sweeps from
640×400 to 1072×688 and back in steps of 6×4 logical pixels. It spaces
requests at least 44 ms apart and checks each size through Sway IPC.
This exercises size changes without synthesizing button presses. IPC
can report pending geometry. Check both `resize_latency.matched` for
submitted generations and `resize_pacing.matched` for pairs with
presentation feedback. The compositor may coalesce intermediate sizes.
The drag workload is diagnostic and does not qualify a release.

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

For a single instrumented run, allow extra startup time and capture at
least 30 minutes of feedback on both the presentation and client clocks.
Record observations of the visible window independently in a JSON file.
Use `visible_intervals_s` and `hidden_intervals_s` arrays of start and end
pairs in absolute client monotonic seconds. With `trace`, `hz`, `workload`
and `visibility` set for that run, check the evidence with

```sh
python3 -B tools/probes/analyze_wayland_pace.py "$trace" --hz "$hz" \
  --output physical --workload "$workload" --metadata "$visibility" \
  --require-eligible
```

Use `continuous` or `interaction` as appropriate. The output type is your
declaration. Check the display and workload independently. The analyzer
reports `unmatched_presented` for displayed buffers it cannot associate
with successful submissions. In the other direction,
`submissions_missing_feedback` counts submissions without an unambiguous
`presented` or `discarded` event between the first and last matched
frames. This excludes unfinished work at the capture boundaries. A null
count means the trace lacks two matched frames. Either unresolved
direction blocks diagnostic eligibility. The analyzer leaves
`release_gate` at `not_evaluated` even for an eligible run.
