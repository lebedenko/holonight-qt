# Everyday desktop performance roadmap

**P4 interaction is underway.** After the [P0 desktop baseline](sdd/desktop-performance-baseline/README.md),
[P3](sdd/memory-footprint/README.md) reduced the memory retained by cached SVGs.
Two matched passes saved 6.66 and 9.41 MiB private across the three applications.
Keep milestone IDs stable and investigate one area at a time.

| Order | Area | Objective |
|---|---|---|
| P0 complete | Representative workloads | Establish the cost attributable to HoloNight |
| P3 complete | Memory footprint | Compact retained SVG buffers |
| P1 complete | Application startup | Preserve style selection and retain the installed launch benchmark |
| P2 complete | Control and icon creation | Make everyday interfaces cheaper to construct |
| P4 in progress | Interaction | Keep navigation, scrolling, resizing and animations smooth |
| P5 | Idle resources | Reduce background CPU use and wakeups |
| P6 | Object lifecycle | Prevent overhead from accumulating during long sessions |
| Deferred indefinitely | Live theme switching | Reconsider only after exhausting the priorities above |

## P0 — Representative workloads

The [measurement contract and findings](sdd/desktop-performance-baseline/README.md)
cover the installed Widgets demo, Quick demo and gallery under Fusion with
and without platform integration and under production HoloNight. The
[profiling guide](performance.md#everyday-desktop-workloads) explains reproduction.
Keep appearance fixed. Live switching remains deferred.

## P1 — Application startup

The [Labwc startup study](sdd/application-startup/README.md) measured a
49 ms cold Quick style difference in both passes. The experimental dependency
split accelerated Widgets but changed the style of a late Quick load.
Keep production selection unchanged and [discovery replacement](sdd/platform-discovery-affinity/README.md)
suspended. Use [installed startup](performance.md#installed-application-startup)
to check future changes.

## P2 — Control and icon creation

The [paired creation study](sdd/control-creation/README.md) found 532
palette builds on one Buttons & Actions page. Instance-local icon palette
reuse reduced initial HoloNight creation by 5.04% and 5.38% and repeated
creation by about 22%. Use the [creation probe](performance.md#control-and-icon-creation)
to check future changes. Preserve ControlPalette and SVG cache behavior.

## P3 — Memory footprint

[P3 measurements](sdd/memory-footprint/README.md) also showed 6.68 and 10.03 MiB
of aggregate PSS savings. The reduction was concentrated in private dirty
pages on a host with transparent huge pages enabled. The P2 study
retained these cache semantics.

## P4 — Interaction

Two exploratory passes used the existing staged HoloNight demos on
headless Labwc at 60 Hz with llvmpipe for Quick. These timings describe
one build. They cannot establish a regression between revisions or
predict GPU presentation latency.

For warm Quick W1, a temporary copy of the desktop probe delayed input
relative to the first frame swap. Each pass rotated the three offsets
over 12 launches each after warm-up. All 72 inputs landed within 1 ms
of target. Values are medians in ms for pass one / pass two. Process
CPU covers the W1 action across threads. The final column measures
the interval from `afterRendering` to `frameSwapped` on the render thread.

| Target offset | Input to next swap | Action CPU | Render end to swap |
|---|---|---|---|
| 8 ms | 26.51 / 26.47 | 59.78 / 59.20 | 16.12 / 16.08 |
| 12 ms | 24.85 / 24.88 | 61.15 / 61.40 | 15.08 / 15.08 |
| 16 ms | 24.84 / 24.83 | 60.87 / 60.52 | 15.12 / 15.15 |

Earlier input increased the wait to the next swap even as action CPU
fell. Compare matched offsets on hardware before attributing the P2
difference to control creation.

Widgets W8 visits Feedback (tab 3) twice per cycle. Across four processes
per pass with 50 cycles each, the median within-process p95 was 2.29 /
2.36 ms from Navigation and 5.47 / 5.47 ms after menu dismissal from
Input. The latter path also had higher process CPU p95 (5.57 / 5.56 ms).
That comparison also changed the source tab.

**Widgets menu dismissal investigation closed.** The
[isolated experiment](performance.md#widgets-menu-dismissal) used the same
Input → Feedback transition on both sides of P3. Both RelWithDebInfo
builds used one probe, HoloNight Dark and a 900 × 692 raster window on
the same headless Labwc output at 60 Hz and 1×. Both paths waited 150 ms
on Input before the optional File menu and Escape. Timing began with the
tab click and ended at the main-window paint callback.

Each cell shows pass one / pass two in ms, taking the median of four
process statistics per pass. Each process ran 50 cycles. The second pass
reversed each round's order. All 1,600 forward transitions passed validation.

| Revision | Path | Elapsed median | Elapsed p95 | CPU median | CPU p95 |
|---|---|---|---|---|---|
| `179673d` | Direct | 5.33 / 5.31 | 5.50 / 5.65 | 5.25 / 5.23 | 5.42 / 5.56 |
| `179673d` | After dismissal | 5.24 / 5.28 | 5.46 / 5.52 | 5.33 / 5.37 | 5.57 / 5.56 |
| `6bd62da` | Direct | 5.38 / 5.29 | 5.65 / 5.69 | 5.28 / 5.21 | 5.56 / 5.58 |
| `6bd62da` | After dismissal | 5.26 / 5.20 | 5.43 / 5.36 | 5.36 / 5.31 | 5.53 / 5.46 |

After dismissal, elapsed p95 was 0.04–0.33 ms lower in all four comparisons
while median process CPU rose by 0.08–0.14 ms. P3's post-dismissal p95
was 0.03 / 0.15 ms lower than the baseline, while direct p95 rose by
0.15 / 0.04 ms. These small shifts give no evidence of a dismissal
slowdown or a P3 regression on that path. The direct path alone reaches
the earlier W8 tail. The experiment does not identify the cause of the
Navigation versus Input difference or measure on-screen presentation.
No menu optimization is indicated.

**Widgets modal dialog probe.** A temporary build of the Widgets demo
timed the Feedback tab's message box with the staged `6bd62da` plugins
on headless Labwc at 1×. Each pass used three processes per configuration,
three warm-ups and 20 measured opens per process. The second pass reversed
the configuration order. The table gives the median of process medians
in ms for pass one / pass two across 360 measured opens.

| Configuration | Click to Show | Show to end of first dialog paint | OK to return |
|---|---|---|---|
| Fusion | 1.20 / 1.19 | 5.06 / 6.00 | 0.35 / 0.35 |
| Fusion with HoloNight platform theme | 1.71 / 1.73 | 5.28 / 6.89 | 0.35 / 0.36 |
| HoloNight style and platform theme | 1.82 / 1.83 | 7.11 / 5.77 | 0.36 / 0.35 |

Creation includes button dispatch and setup through delivery of the
dialog's Show event. First paint includes event-loop waiting and excludes
presentation. The probe clicked OK 50 ms after paint and excluded that
delay from dismissal. The platform theme added about 0.5 ms before Show
in both passes and the style added about 0.1 ms. Paint ordering changed
between passes and dismissal stayed close. These exploratory runs overlapped
local builds. Repeat on an idle machine and profile setup before considering
a production change. Local probe and samples are in `build/p2/modal/`.

The [Widgets keyboard checks](qt-widgets-style-roadmap.md#keyboard-focus-on-form-controls)
confirmed missing radio focus and clipped checkbox outlines. Tab navigation
passed without a painting change. These rendering checks establish interaction
correctness only. Next, repeat the three modal configurations above on an idle
machine, isolating platform-theme and style setup costs before profiling.
Then measure scrolling and resize frame pacing.

Check scrolling and delegate recycling, keyboard focus, hover, press and
selection feedback, popup transitions, resizing and layout recalculation.
Measure frame pacing and missed frames on Wayland. Revisit
[surface geometry](sdd/surface-resize/README.md) only if representative
workloads reveal a visible problem.

## P5 — Idle resources

The [initial audit](performance-audit.md) and P0 concurrent idle groups found
no consistent excess CPU use. Direct scheduler wakeups remain unmeasured. Check the icon provider's 200 ms timer and other
periodic work, filesystem watchers, configuration monitoring, repaints and
binding evaluations. Measure CPU wakeups and assess potential battery impact.

## P6 — Object lifecycle

Repeat window and popup creation and destruction, page navigation and
delegate turnover over long sessions. Track memory growth, cache eviction,
objects, connections and resources after teardown. Distinguish genuine
leaks from bounded caching and allocator retention.

## Deferred indefinitely — Live theme switching

The [appearance study](sdd/appearance-profile/README.md) found 12 icon
request evaluations per button during a palette change. The avoidable cost
remains uncertain. Preserve the benchmarks and findings for future reference.

## How to evaluate each milestone

1. Identify a recurring workload users experience.
2. Measure a representative baseline with stable appearance settings.
3. Isolate HoloNight's contribution using matched comparisons.
4. Estimate how much of that cost can be recovered.
5. Implement the smallest change justified by the evidence.
6. Verify the improvement and check for regressions.
7. Document the outcome here, including rejected and deferred approaches.

Rank opportunities by frequency, measured impact, affected applications and
implementation risk. Use synthetic benchmarks to isolate an observed problem.
A synthetic result alone cannot justify production changes. Close an
investigation when the likely benefit is negligible or evidence is inconclusive.

Preserve appearance, behavior, accessibility and public APIs. Validate
relevant Widgets and Quick workloads, including fractional scaling. For
production changes, run focused regression tests, `task test` and local
`task check`. Keep this work inside `holonight-qt`. Start ecosystem-wide
measurements in a separate session at the umbrella root.
