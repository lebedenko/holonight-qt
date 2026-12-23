# Live appearance propagation

The [audit](../../performance-audit.md) measured a 75.77 ms synchronous
stall when changing scheme and shape together. This study separates the two
changes and tests which controls reproduce the cost on baseline `a383a8b`.
Discovery work remains suspended. Only the profiling harness changes.

## Reproduction

Use the [Linux profiling setup](../../performance.md), NumPy and an idle
Wayland desktop. Keep power settings and inherited affinity unchanged.
Leave the desktop visible and avoid other workloads during collection.
The optional traces require qmlprofiler, Valgrind and callgrind_annotate.

```sh
task perf:build
cmake --preset profile-qml
cmake --build --preset profile-qml --target profile_quick
task perf:appearance-profile -- --profiles
```

The task writes under `build/perf/appearance-…`. Omit `--profiles` to skip
the debug build and trace tools. Use `--smoke` for one measured round per
pass or `--report build/perf/appearance-…` to regenerate the timing reports
without opening windows. Keep `task perf:appearance` for the original pair.

## Measurement contract

Each process opens one 800 × 600 Quick window with the staged production
theme, explicit Holonight style and a private Dark 1.0 configuration. A
reader-only window provides the baseline. The other windows have a 10 × 10
grid of palette samples, surface frames, centered folder icon buttons or
frames with both buttons and samples as in the original workload. The
button-only cells use plain Items to preserve positions.

After the first swap the probe writes the target document, closes it and
times the synchronous QML reload. It requests an update even for unchanged
content and records cumulative time through the next frameSwapped callback.
This measures neither physical presentation nor file watcher latency.
The driver checks reader ownership, file watches, signal counts, revision,
fixture size and icon readiness, and records memory and plugin mappings
while the child waits after timing.

Each pass runs offscreen software then Wayland sequentially. Each backend
gets one excluded observation per case followed by 20 rounds. A cyclic
rotation places each case in each position once. Pass two reverses the base
order. The driver records affinity and the raw rows in `affinity.json` and
`appearance.jsonl`. Reporting rejects missing, duplicate or reordered rows
and mixed display settings. No passes or backends are pooled.

For each fixture and round, subtract unchanged U from palette P, shape S
and combined C separately. Interaction is C − P − S + U. The Markdown
report shows medians and percentile 95% intervals for the median from
10,000 complete-round resamples with seed 20261223. JSON adds nearest-rank
p95, maximum, population standard deviation and memory distributions.
Smoke intervals carry no inferential weight.

Separate software processes attach signal spies to resolved shapes, paths,
sample colors, button radii and icon request objects. Counts describe
property notifications, which can differ from actual image decodes or paints.
For every case at 1× and 1.25×, compare updated paths, sample and surface
colors, icon foregrounds, button radii and captured pixels with a separate
process constructed at the target and given an unchanged reload. Keep both
images and record successful comparisons in `diagnostics.jsonl`.

## Results

Local run `build/perf/appearance-20261223-222237-342654` used Qt 6.12.1
RelWithDebInfo on an i9-14900HX with CPUs 0–31 available. Software ran at
1× and Wayland used OpenGL at 2× and 240 Hz. The matrix contains 1,600
timed processes and 80 excluded observations. All had one reader and one
file watch. Unchanged reloads kept the revision and emitted nothing. Every
other reload advanced the revision once and emitted appearanceChanged once.
Only scheme changes emitted paletteChanged and themeChanged. Only scale
changes emitted shapeChanged. All 40 visual comparisons matched.

Median synchronous times in ms follow. The last column includes the wait
through the next swap for the populated combined case.

| Backend and pass | Populated unchanged | Palette | Shape | Combined | Combined through swap |
|---|---:|---:|---:|---:|---:|
| Software 1 | 0.14 | 78.24 | 2.49 | 81.05 | 97.45 |
| Software 2 | 0.19 | 109.01 | 4.35 | 130.23 | 156.36 |
| Wayland 1 | 0.16 | 84.08 | 3.17 | 88.98 | 132.67 |
| Wayland 2 | 0.17 | 85.09 | 3.34 | 92.08 | 148.05 |

Median within-round palette costs over unchanged in ms isolate the
workload. The last column gives the populated interaction with its 95%
interval. Paired medians need not equal differences of marginal medians.

| Backend and pass | Reader | Bindings | Surfaces | Icons | Populated | Interaction [95% CI] |
|---|---:|---:|---:|---:|---:|---:|
| Software 1 | 0.10 | 0.15 | 0.87 | 77.48 | 78.11 | 0.18 [−0.64, 0.61] |
| Software 2 | 0.13 | 0.26 | 1.60 | 108.49 | 108.82 | −0.03 [−12.99, 1.30] |
| Wayland 1 | 0.18 | 0.23 | 0.91 | 84.46 | 83.92 | 2.02 [1.50, 2.42] |
| Wayland 2 | 0.13 | 0.29 | 1.11 | 86.53 | 84.93 | 3.42 [1.55, 5.42] |

The second passes were noisy. The icon palette delta reached p95 values
of 242 ms on software and 264 ms on Wayland. The dominant workload was
consistent, but small differences between fixtures and exact speedup
predictions are unreliable. Wayland also includes substantial swap latency
even for an empty window. No inference about compositor cost follows from
these measurements.

## Attribution and decision

Palette changes with 100 icon buttons reproduced most of the populated
stall on both backends. The same 100 samples without controls took less
than 0.3 ms over unchanged. Each effective change notified 100 resolved
surface shapes, but only scale changes altered paths and button radii.
Palette-only and combined each updated 100 explicit palette samples and
emitted 1,200 icon request notifications. Shape-only emitted zero requests.

For the combined transition, QML traces independently recorded 1,200
starts of the HnIcon `_request` binding inside reload for both icon-bearing
fixtures and zero for surfaces. This binding passes multiple dependent
colors and revisions to HnIconProvider.request. The Qt profiler exported
negative binding durations, so `qml-counts.json` counts starts only.

Callgrind collected only while Holonight::AppearanceReader::reload ran.
It counted 1,033 million instructions for populated, 1,010 million for
icons and 37 million for surfaces. HnIconProvider::request accounted for
242 million inclusive instructions in each icon-bearing case (23.44% and
23.99% respectively). Valgrind reported brk segment growth warnings, but
all three processes completed the combined transition and rendered
successfully. These diagnostic counts are separate from timing samples.

**Decision.** Repeated construction of requests for intermediate palette
states is the leading suspect. The isolated palette cost consistently
exceeds 10% of populated synchronous reload time, but it includes the
necessary final render. Neither instruction shares nor the binding counts
establish that the *avoidable* portion exceeds 10% in both passes.
Defer a production optimization milestone. A controlled benchmark-only
comparison that issues one final request per button and preserves the
reference images could quantify that portion. No change to discovery,
appearance configuration, controls, public interfaces or installation is
part of this study.
