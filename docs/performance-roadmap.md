# Everyday desktop performance roadmap

**P0–P6 are complete. Live theme switching remains deferred.**
The [hardware study](#p49--hardware-backed-wayland-frame-pacing-and-presentation)
led to a [Navigation list change](#p410--quick-scrolling-and-delegate-lifecycle)
that reduced presentation p95 by 34.5%. After the [P0 desktop baseline](sdd/desktop-performance-baseline/README.md),
[P3](sdd/memory-footprint/README.md) reduced the memory retained by cached SVGs.
Two matched passes saved 6.66 and 9.41 MiB private across the three applications.
Keep milestone IDs stable and investigate one area at a time.

| Order | Area | Objective |
|---|---|---|
| P0 complete | Representative workloads | Establish the cost attributable to HoloNight |
| P3 complete | Memory footprint | Compact retained SVG buffers |
| P1 complete | Application startup | Preserve style selection and retain the installed launch benchmark |
| P2 complete | Control and icon creation | Make everyday interfaces cheaper to construct |
| P4 complete | Interaction | Keep navigation, scrolling, resizing and animations smooth |
| P5 complete | Idle resources | Reduce background CPU use and wakeups |
| P6 complete | Object lifecycle | Prevent overhead from accumulating during long sessions |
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
fell. The matched hardware offsets in P4.9 below also leave the cause of
the historical P2 difference unresolved.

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

### P4.1 — Widgets modal dialogs

The temporary `6bd62da` probe suggested extra setup work but overlapped
local builds. The [installed benchmark](performance.md#widgets-modal-dialogs)
repeated the experiment on `019e5b0` (RelWithDebInfo, Qt 6.12.1, Core
i9-9900K) with HoloNight Dark on private headless Labwc, Pixman, 60 Hz,
1×. Each pass rotated three fresh processes per configuration. Each
process opened the Feedback information box 23 times. All 360 measured
opens after warm-up passed the dialog checks. A separate 125% offscreen
smoke test passed all three configurations.

Values are milliseconds for pass one / pass two. Each column gives the
median across processes of the indicated statistic. A is Fusion alone,
B adds HoloNight platform integration and C also uses the HoloNight style.

| Case | Phase | Elapsed median | Elapsed p95 | CPU median | CPU p95 |
|---|---|---|---|---|---|
| A | setup | 3.151 / 3.125 | 3.323 / 3.267 | 3.103 / 3.076 | 3.211 / 3.222 |
| A | paint | 2.713 / 2.690 | 3.775 / 3.696 | 2.823 / 2.829 | 3.798 / 3.817 |
| A | dismiss | 0.691 / 0.658 | 0.750 / 0.767 | 0.678 / 0.664 | 0.898 / 0.914 |
| B | setup | 3.710 / 4.116 | 4.454 / 5.426 | 3.723 / 4.056 | 4.443 / 5.332 |
| B | paint | 1.576 / 2.678 | 4.787 / 4.094 | 1.629 / 2.832 | 4.909 / 4.217 |
| B | dismiss | 0.299 / 0.518 | 0.499 / 0.708 | 0.296 / 0.522 | 0.519 / 0.723 |
| C | setup | 4.653 / 4.702 | 5.152 / 5.407 | 4.583 / 4.628 | 5.075 / 5.452 |
| C | paint | 3.342 / 3.372 | 3.875 / 3.871 | 3.505 / 3.471 | 4.028 / 3.997 |
| C | dismiss | 0.694 / 0.723 | 0.764 / 0.778 | 0.693 / 0.718 | 0.830 / 0.860 |

Setup covers button dispatch through Show. Paint includes waiting through
a queued callback after first dialog paint, a later boundary than the
temporary probe. Dismissal covers OK through return, excluding the 50 ms
dwell. CPU includes all process threads. Neither input delivery from a
device nor on-screen presentation is measured.

In the planned run (about 92% host CPU idle), B added 0.56 / 0.99 ms
of median elapsed setup over A and C added another 0.94 / 0.59 ms over B.
C exceeded A by 1.50 / 1.58 ms elapsed and 1.48 / 1.55 ms CPU. C's
paint median was 0.63 / 0.68 ms higher than A's, with dismissal within
0.07 ms. The first round was unusually fast across all cases. A second
complete run (90% idle) put B above A by 2.12 / 2.28 ms but C minus A
changed sign (−0.60 / +2.31 ms). A CPU-pinned diagnostic overlapped
heavy background work and is excluded. With three processes per case
and variable host speeds, the timing differences are too unstable to
assign a fixed cost to the style or predict the savings.

A separate Callgrind run used a temporary copy of the benchmark plugin
with collection toggled only from click to Show on opens four through six.
The three setups together took 9.91 / 15.63 / 16.73 million instructions
in A / B / C. In B and C, `HnIconEngine::scaledPixmap` led to
`IconRenderer::renderSvg` and `recolorSvg` (8.70 / 8.68 million inclusive).
PCRE2 JIT compilation alone accounted for 7.58 / 7.57 million instructions
(48% / 45% of setup). These nested counts overlap. Instruction shares
cannot predict elapsed savings.

### P4.2 — Reuse SVG color-role expressions

Compare `4597ee5` with a function-local table of eight regular expressions
and color member pointers in `colorDeclarations`. Colors and matches stay
local to each call. Invalid colors still leave authored declarations intact.

Build each revision in a separate Ninja tree with RelWithDebInfo,
`BUILD_TESTS`, `BUILD_DEMO` and `BUILD_BENCHMARKS` enabled. Install into
separate local prefixes. Use the baseline desktop probe for both, select
each prefix's libraries and plugins, and check the mapped plugin paths
and style in every process. Use the P4.1 machine, appearance and private
compositor settings above, pinning the Widgets process to logical CPU 6.

Run 12 baseline-versus-baseline pairs in C first. Then rotate ABC, BCA,
CAB for 12 rounds per pass, reversing case order in pass two. Alternate
build order by round and invert it in pass two. For each fresh process,
save the first open separately and use the [P4.1 timings](../benchmarks/modal_dialog.py)
after three warm-ups for 20 measured opens (2,880 total). Compare process
medians and process p95s separately. Report median paired percentage changes
and bootstrap the median of paired millisecond differences within each pass
using [5,000 draws with seed 20261224](../benchmarks/desktop_report.py).

Host CPU saturation began during the first noise check. We discarded
that attempt. For the repeat, require at least 75% host idle for
one second before each pair and during each process, retrying the whole
pair if either misses the threshold. Keep builds and profiling separate.

Host idle averaged 94% during the accepted modal run. Same-build C setup
differed by 0.1% (95% interval −0.0005 to +0.018 ms). The table gives
baseline → candidate medians across processes in ms. Savings and their
95% intervals use paired rounds, so they can differ from the difference
between the two medians.

| Case | Pass | Setup | Setup p95 | CPU setup | CPU setup p95 | Elapsed saving | 95% interval (ms) |
|---|---|---|---|---|---|---|---|
| A | 1 | 3.139 → 3.126 | 3.309 → 3.339 | 3.091 → 3.086 | 3.250 → 3.268 | 0.3% | −0.004 to 0.028 |
| A | 2 | 3.137 → 3.142 | 3.317 → 3.318 | 3.088 → 3.083 | 3.252 → 3.251 | <0.1% | −0.021 to 0.021 |
| B | 1 | 4.335 → 2.753 | 4.588 → 2.870 | 4.257 → 2.706 | 4.494 → 2.819 | 36.5% | 1.575 to 1.656 |
| B | 2 | 4.319 → 2.754 | 4.453 → 2.818 | 4.252 → 2.707 | 4.373 → 2.772 | 36.3% | 1.553 to 1.578 |
| C | 1 | 4.685 → 3.141 | 4.883 → 3.291 | 4.611 → 3.089 | 4.790 → 3.222 | 32.9% | 1.532 to 1.563 |
| C | 2 | 4.689 → 3.139 | 4.908 → 3.353 | 4.614 → 3.082 | 4.811 → 3.284 | 33.0% | 1.190 to 1.553 |

With P4.1 Callgrind collection limited to click through Show on opens
four to six, setup fell from 15.49 to 7.53 million instructions in B
and 16.53 to 8.56 million in C. Neither candidate profile contained
`pcre2_jit_compile_16` (7.57 million instructions each before). A stayed
near 9.9 million.

First-open setup changed by +2.6% / +1.2% in B and +0.8% / +0.6% in C.
C paint changed by −2.3% / +1.8% and dismissal by +0.5% / +2.1%, with
both elapsed and CPU p95 increases below 3%. B paint improved by
11.5% / 17.2%, but dismissal rose 16.1% / 5.1% (p95 +10.5% / +6.1%).
The B dismissal increase exceeded 10% only in pass one (0.437 → 0.515 ms).
A separate profile of three dismissals counted 1.088 → 1.086 million
instructions. In a diagnostic with 100 ms of CPU work immediately before
timing OK (12 B pairs, three warm-ups and ten measured opens), both
medians were 0.194 ms, with a paired interval of −0.008 to +0.002 ms.
The difference was sensitive to the preceding workload. This changed
dwell condition does not rule out a small slowdown at the original dwell.

Fresh Widgets W1 processes used the same paired schedule. Startup through
the first interaction and first visual callback varied widely. B startup
rose 9.4% / 11.6% with both intervals spanning zero, while even A appeared
35–42% faster. C first visual timing changed by +26.6% / +24.3% in the
modal runs and −16.0% / −18.6% in W1, all intervals spanning zero.

Repeating W1 with 100 ms of CPU work on the pinned core
before each launch raised its median reported frequency from 0.8 to
4.8 GHz. Paired changes in startup, first visual and CPU time were then
within 0.5% in every case. These diagnostics suggest sensitivity to CPU
speed and cannot predict latency on an idle desktop.

Private memory and PSS from `smaps_rollup` after W1 and after 23 opens
changed by at most 0.1% (rounded paired medians). In C after repeated
opens, median private memory stayed near 25,420 KiB and PSS near
39,090 KiB. Both installations passed the 125% offscreen smoke test.
Raw pixels matched for all 108 images from the renderer, Widgets engine
and Quick provider using the eight-role fixture, light and dark palettes,
normal, selected and disabled states, sizes 24 and 32, and 1×, 1.25× and 2×.

**Decision — keep expression reuse.** Both C passes saved about 1.55 ms
per warmed setup, well above noise and the 5% threshold. B improved
consistently and A showed no systematic change. This result applies to
repeated setup in the installed demo. Desktop presentation, coordinated
installation and cross-project acceptance remain deferred.

### P4.3 — Widgets item-view scrolling

The [incremental probe](performance.md#widgets-item-view-scrolling) ran on
Qt 6.12.1, CPU 6, Labwc headless Wayland with Pixman, 60 Hz, 1× and a
900 × 692 demo window. Both passes used the same Dark configuration.
For each view, six rounds rotated A (Fusion), B (Fusion with HoloNight
platform integration) and C (full HoloNight), reversing order in pass two.
Each cell below gives the two process medians in milliseconds for 120 steps.

| View | Case | CPU | Elapsed | Median interval | p95 interval |
|---|---|---|---|---|---|
| List | A | 64.2 / 69.9 | 64.9 / 70.8 | 0.335 / 0.347 | 1.321 / 1.378 |
| List | B | 96.6 / 95.9 | 97.6 / 96.8 | 0.502 / 0.501 | 2.338 / 2.298 |
| List | C | 78.2 / 92.9 | 78.7 / 93.9 | 0.473 / 0.481 | 1.208 / 2.164 |
| Tree | A | 76.0 / 75.3 | 76.8 / 76.1 | 0.386 / 0.387 | 1.548 / 1.547 |
| Tree | B | 74.5 / 74.9 | 75.3 / 75.7 | 0.377 / 0.375 | 1.549 / 1.493 |
| Tree | C | 67.7 / 61.5 | 68.4 / 62.1 | 0.341 / 0.277 | 1.253 / 1.033 |
| Table | A | 74.1 / 74.3 | 74.9 / 75.2 | 0.363 / 0.366 | 1.478 / 1.512 |
| Table | B | 77.0 / 76.3 | 77.8 / 77.1 | 0.386 / 0.388 | 1.510 / 1.460 |
| Table | C | 68.8 / 69.9 | 69.6 / 70.6 | 0.341 / 0.363 | 1.318 / 1.358 |

Only the list repeatedly cost more with full HoloNight. It repeats the same
file icon. In a separate offscreen Callgrind run collecting inside
`QListView::paintEvent`, C spent 42% of instructions resolving icons and
34% rendering images. Item sub-element geometry accounted for 24% inclusive.
These paths overlap. Reusing a rendered SVG preserves live asset lookup and
avoids changing geometry or file invalidation.

**Decision — reuse one small SVG image per thread in the Widgets icon engine.**
The entry holds up to 128 × 128 pixels (64 KiB of ARGB data). It matches
the content revision, pixel size, symbolic treatment and eight resolved
colors. Each request assigns its own device ratio. Raster images and larger
SVGs bypass reuse. This test measures repeated artwork, so it cannot predict
savings for a directory of unique thumbnails.

Two further passes alternated baseline and candidate order over ten matched
pairs per case per pass, with 400 list steps per process. Median paired CPU
fell 17.1% / 17.2% in B and 20.2% / 18.9% in C, clearing the 5% threshold.
C improved in 9 of 10 pairs each time. Elapsed time fell 20.1% / 18.9%
and median intervals fell 26.7% / 26.0% in C.

There was a tail cost. C process p95 medians rose from 1.233 to 1.349 ms
and 1.207 to 1.349 ms. B rose from 1.257 to 1.291 and 1.246 to 1.325 ms.
Excluding the first 40 intervals as a diagnostic, C p95 fell from 0.598
to 0.451 and 0.593 to 0.471 ms. Neither study recorded any intervals over
one or two refresh periods. These are queued paint callbacks. Physical
presentation and missed frames remain unmeasured. Keep tree, table and
scrollbar geometry unchanged. See the [Widgets checks](qt-widgets-style-roadmap.md#item-view-scrolling).

### P4.4 — Widgets window resizing

The [resize probe](performance.md#widgets-window-resizing) completed two
matched passes on Qt 6.12.1, CPU 6, headless Labwc with Pixman, 60 Hz,
1× and Dark. All 8,640 steps in 72 processes reached the requested size.
A is Fusion, B adds the HoloNight platform plugin and C uses full HoloNight.
Cells show pass one / pass two medians across six processes, in milliseconds.

| Page | Case | CPU | Elapsed | Request median | Request p95 | Interval median | Interval p95 |
|---|---|---|---|---|---|---|---|
| Input | A | 433.8 / 471.9 | 436.2 / 474.7 | 3.36 / 3.48 | 4.26 / 4.90 | 3.37 / 3.49 | 4.28 / 4.91 |
| Input | B | 473.2 / 497.6 | 475.8 / 500.5 | 3.57 / 3.75 | 4.61 / 5.09 | 3.58 / 3.76 | 4.63 / 5.10 |
| Input | C | 461.5 / 494.7 | 463.9 / 497.5 | 3.54 / 3.65 | 4.42 / 5.04 | 3.55 / 3.66 | 4.46 / 5.06 |
| Navigation | A | 747.8 / 733.0 | 751.7 / 736.6 | 4.77 / 4.77 | 6.09 / 5.89 | 5.82 / 5.80 | 7.32 / 7.10 |
| Navigation | B | 864.9 / 847.5 | 869.1 / 851.6 | 5.81 / 5.74 | 7.12 / 6.66 | 6.86 / 6.81 | 8.20 / 7.99 |
| Navigation | C | 783.9 / 761.1 | 787.8 / 764.8 | 5.09 / 5.03 | 6.29 / 5.93 | 6.18 / 6.07 | 7.51 / 7.07 |

Of 8,568 callback intervals, nine exceeded one refresh period (A/B/C
totals of 2/3/4) and none exceeded two. These are application timings.
Physical frame presentation remains unmeasured. Full HoloNight used
6.4% / 4.8% more CPU on Input and 4.8% / 3.8% more on Navigation than
plain Fusion. Request p95 rose by 0.04–0.21 ms. Both CPU and request p95
were lower with C than B on both pages in both passes.

Splitting by direction, the C versus A p95 gap on Input was larger
while growing (+0.56 / +0.28 ms) than shrinking (+0.02 / +0.10 ms).
On Navigation the growing gap was +0.12 / +0.18 ms, while shrinking
changed sign. Separate offscreen Callgrind runs covered setup and one
40-step cycle in `Workload::run` per case. In C, painting and flushing
accounted for 75% / 83% of instructions on Input / Navigation.
`QLayout::activate` and `QBoxLayout::setGeometry` each accounted for
under 2%. Style sub-element geometry reached 20% / 12%. Navigation
icon resolution reached 19%, while SVG rendering took under 0.1%.
Inclusive costs overlap. C executed fewer instructions overall than A
on both pages, so these profiles cannot explain the Wayland timing gap
by instruction counts alone.

**Decision — keep production behavior unchanged.** The profiles did
not isolate redundant layout work or a safe change with a reproducible
5% CPU or elapsed-time gain. Caching geometry or bypassing live icon
resolution would introduce invalidation risks. The [layout checks](qt-widgets-style-roadmap.md#window-resizing)
found no resize defect requiring a fix.

### P4.5 — Widgets item-view interaction

The [interaction probe](performance.md#widgets-item-view-interaction)
alternated keyboard and pointer selection between visible items in the
installed demo. Two matched passes used private headless Labwc with Pixman,
60 Hz, scale 1, Dark, a 900 × 692 window and CPU 6. Each pass rotated six
fresh processes per view and case, reversing order in pass two. A is Fusion,
B adds HoloNight platform integration and C uses full HoloNight.

Values are medians of process statistics in ms, pass one / pass two.
CPU covers 120 inputs. Latency ends at the queued viewport paint callback.
Intervals measure consecutive callbacks. Neither measures presentation.

| View | Case | CPU | Latency median | Latency p95 | Interval median | Interval p95 |
|---|---|---|---|---|---|---|
| List | A | 54.658 / 73.375 | 0.316 / 0.362 | 0.851 / 1.360 | 0.335 / 0.387 | 0.911 / 1.451 |
| List | B | 137.948 / 136.286 | 0.771 / 0.766 | 3.866 / 3.809 | 0.804 / 0.799 | 4.158 / 4.100 |
| List | C | 125.506 / 125.072 | 0.657 / 0.662 | 3.347 / 3.432 | 0.691 / 0.695 | 3.671 / 3.686 |
| Tree | A | 72.704 / 73.394 | 0.366 / 0.367 | 1.398 / 1.410 | 0.373 / 0.374 | 1.428 / 1.453 |
| Tree | B | 61.501 / 77.683 | 0.374 / 0.396 | 1.048 / 1.621 | 0.381 / 0.402 | 1.090 / 1.650 |
| Tree | C | 77.189 / 74.562 | 0.390 / 0.380 | 1.530 / 1.518 | 0.393 / 0.386 | 1.558 / 1.552 |
| Table | A | 66.088 / 67.316 | 0.352 / 0.350 | 1.174 / 1.127 | 0.359 / 0.358 | 1.202 / 1.153 |
| Table | B | 70.743 / 59.855 | 0.364 / 0.339 | 1.199 / 0.867 | 0.369 / 0.342 | 1.226 / 0.885 |
| Table | C | 67.175 / 67.424 | 0.349 / 0.355 | 1.143 / 1.168 | 0.356 / 0.361 | 1.186 / 1.222 |

The list had the largest cost. It was already present in B, where CPU
and p95 latency exceeded C in both passes. Tree and table CPU differences
between B and C changed direction. The comparison isolates no production
optimization with a repeatable 5% gain. Keep icon caching and performance
behavior unchanged. The [visual fixes](qt-widgets-style-roadmap.md#item-view-interaction)
address viewport hover and a focus edge that disappeared into selection
on Frost.

The [Widgets keyboard checks](qt-widgets-style-roadmap.md#keyboard-focus-on-form-controls)
confirmed missing radio focus and clipped checkbox outlines. Tab navigation
passed without a painting change. These rendering checks establish interaction
correctness only.

### P4.6 — Widgets popup interaction

The [popup runner](performance.md#widgets-menu-and-combo-popups) exercised
the installed demo's File menu and non-editable combo in Dark. Private
headless Sway used Pixman, 60 Hz, scale 1, CPU 6 and a 900 × 720 window.
A native Shift event before timing gave Qt a Wayland input serial for
the popup grab. Without it the popup closed before exposure.

A is Fusion, B adds HoloNight platform integration and C uses full HoloNight.
Each pass rotated three fresh processes per case and popup. Pass two
reversed each round. Each process saved its first cycle and measured
20 after three warm-ups (720 repeated cycles in total). Values are medians
of process statistics in ms, pass one / pass two. Opening ends at the first
popup paint callback. CPU covers the same opening phase.

| Popup | Case | First open | Repeated open | Open p95 | Open CPU | CPU p95 |
|---|---|---|---|---|---|---|
| Menu | A | 3.326 / 3.279 | 2.069 / 2.082 | 2.202 / 2.207 | 2.020 / 2.040 | 2.165 / 2.160 |
| Menu | B | 3.151 / 3.308 | 2.099 / 2.153 | 2.243 / 2.258 | 2.062 / 2.116 | 2.214 / 2.213 |
| Menu | C | 3.741 / 3.764 | 2.658 / 2.549 | 2.784 / 2.720 | 2.601 / 2.494 | 2.727 / 2.671 |
| Combo | A | 3.394 / 3.467 | 2.003 / 1.997 | 2.083 / 2.150 | 1.961 / 1.953 | 2.042 / 2.104 |
| Combo | B | 3.823 / 3.701 | 2.178 / 2.175 | 2.306 / 2.334 | 2.133 / 2.130 | 2.254 / 2.277 |
| Combo | C | 3.884 / 3.927 | 2.737 / 2.751 | 2.942 / 2.916 | 2.678 / 2.704 | 2.890 / 2.863 |

Down and Up each end at the highlight paint callback. Dismissal runs
from Escape until Hide. Restoration runs from Hide until the original
combo has focus, including the second Escape when needed. Raw samples
retain p95 and process CPU for each phase. No phase measures presentation.

| Popup | Case | Down | Up | Dismissal | Restoration |
|---|---|---|---|---|---|
| Menu | A | 0.853 / 0.812 | 0.709 / 0.726 | 0.089 / 0.157 | 0.115 / 0.116 |
| Menu | B | 0.835 / 0.857 | 0.730 / 0.727 | 0.156 / 0.156 | 0.118 / 0.117 |
| Menu | C | 1.191 / 1.180 | 1.118 / 1.131 | 0.082 / 0.082 | 0.116 / 0.121 |
| Combo | A | 0.670 / 0.822 | 0.715 / 0.734 | 0.102 / 0.100 | 0.067 / 0.071 |
| Combo | B | 0.742 / 0.772 | 0.671 / 0.673 | 0.102 / 0.104 | 0.072 / 0.066 |
| Combo | C | 1.095 / 1.069 | 1.070 / 1.067 | 0.196 / 0.144 | 0.068 / 0.069 |

Across the two passes, C added 0.40–0.56 ms to repeated File opening
and 0.56–0.58 ms to combo opening relative to B. Highlight changes
also took longer in C. Focus restoration stayed within 0.01 ms of B
for both popups.

In separate offscreen Callgrind runs at 100%, ten cycles per case inside
`PopupProbe::measure` used 19.8 / 22.5 / 38.2 million instructions (A/B/C)
for File and 22.6 / 26.4 / 38.3 million for the combo. In C, menu painting
accounted for 72% of File instructions and list painting for 48% in the
combo. Fusion's delegated control painting accounted for 52% and 40%
respectively. Inclusive costs overlap. Setting clip paths accounted for
2.7% in File. These counts do not establish elapsed-time savings.

Keep the [menu highlight correction](qt-widgets-style-roadmap.md#popup-interaction).
The profiles did not identify a safe optimization with a repeatable 5%
gain. Keep popup construction, item layout and caching unchanged.

### P4.7 — Quick delegate recycling

The [recycling runner](performance.md#quick-delegate-recycling) compared
fresh and pooled rows in two passes on private headless Labwc, Pixman,
Qt Quick software rendering, scale 1, CPU 6 and HoloNight Dark. Each entry
gives the first and second pass medians over six fresh processes. Each
process completed a warm-up and a measured round trip. Callback times
include event delivery. P4.9 covers hardware presentation.

| Style and row | Reuse | CPU ms | Elapsed ms | Median step µs | Median callback ms | p95 callback ms |
|---|---|---|---|---|---|---|
| Fusion standard | Off | 88.7 / 79.3 | 1973 / 1963 | 102.5 / 81.8 | 16.43 / 16.36 | 16.70 / 16.50 |
| Fusion standard | On | 76.7 / 70.7 | 1971 / 1964 | 85.8 / 78.5 | 16.41 / 16.36 | 16.83 / 16.54 |
| Holonight standard | Off | 106.3 / 106.7 | 1938 / 1937 | 129.0 / 133.8 | 16.13 / 16.12 | 16.42 / 16.35 |
| Holonight standard | On | 61.2 / 58.4 | 1970 / 1964 | 64.8 / 62.2 | 16.40 / 16.36 | 16.65 / 16.50 |
| Holonight shared | Off | 131.6 / 130.9 | 1940 / 1938 | 182.5 / 163.0 | 16.14 / 16.13 | 16.39 / 16.37 |
| Holonight shared | On | 84.6 / 82.4 | 1966 / 1965 | 102.8 / 96.8 | 16.39 / 16.37 | 16.68 / 16.55 |
| Holonight rich | Off | 193.2 / 183.4 | 1969 / 1964 | 117.8 / 126.0 | 16.41 / 16.36 | 16.86 / 16.56 |
| Holonight rich | On | 146.9 / 130.2 | 1976 / 1964 | 44.0 / 49.0 | 16.44 / 16.37 | 16.90 / 16.58 |

Reuse reduced median process CPU by 13.6% / 10.8% for Fusion standard,
42.4% / 45.2% for Holonight standard, 35.7% / 37.0% for shared rows and
24.0% / 29.0% for rich rows. Elapsed time stayed within 2% of fresh
creation. The largest p95 increase was 0.30 ms. These are CPU savings
under compositor pacing. Other verification ran on the host during the
study, so small differences in callback timing merit a quiet-host rerun.

Standard and shared rows started with 13 live instances and peaked at 16.
Fresh traversal created and destroyed 58. Pooling replaced those operations
with 58 reuse events, 56 of which changed the index. The rich case started
with nine, peaked at 11 and replaced 38 creations and destructions with 38
reassignments. Fresh lists returned to the initial count. Pooled lists kept
the peak count, with no growth between warm-up and measurement.

Separate offscreen Callgrind runs over both rich traversals used 1.643
billion instructions with fresh rows and 1.308 billion with reuse. Loader
completion fell from 10.1% to 0.3% of instructions and icon requests from
2.8% to 0.6%. Reassignment still refreshes bindings and changes optional
actions. Loading a source component accounted for 1.5% and layout polish
for 0.9% with reuse. Inclusive costs overlap.

Keep recycling opt-in for views with model-owned state. The rendering
matrix found no stale actions, selection or interaction state after
reassignment. Two-line rows need space for larger fonts. The fixture
accounts for this without changing shared control sizing. Do not retain
hidden actions or add an icon cache on this evidence. Neither change
demonstrated a separate 5% gain in both passes. Revisit layout during P4.8
and longer-term pool retention during P6.

### P4.8 — Quick resizing and layout

The [incremental resize study](performance.md#quick-resize-and-layout)
ran on private headless Labwc with Pixman, Qt 6.12.1 software rendering,
60 Hz, scale 1, CPU 6 and Dark appearance. Both passes completed 144
installed processes in total (17,280 timed requests) plus 96 fixed-window
fixture processes (11,520). A and B use Fusion without and with platform
integration respectively. C uses full HoloNight.

Each pair gives the two pass medians across six independent processes.
CPU and elapsed times cover 120 requests. Call is the median synchronous
request. Latency runs from the request to a matching swap. Interval runs
between swaps. All times are milliseconds.

| Workload | Case | CPU | Elapsed | Call | Median latency | p95 latency | p95 interval |
|---|---|---|---|---|---|---|---|
| Demo input | A | 180.9 / 169.8 | 181.8 / 170.8 | 0.219 / 0.217 | 1.37 / 1.33 | 1.83 / 1.57 | 2.16 / 2.13 |
| Demo input | B | 177.4 / 169.3 | 178.3 / 170.3 | 0.216 / 0.216 | 1.36 / 1.34 | 1.71 / 1.51 | 2.17 / 2.06 |
| Demo input | C | 181.0 / 176.2 | 181.8 / 177.5 | 0.281 / 0.281 | 1.39 / 1.39 | 1.76 / 1.57 | 2.23 / 2.18 |
| Demo text | A | 165.3 / 162.7 | 166.2 / 163.6 | 0.223 / 0.224 | 1.26 / 1.25 | 1.63 / 1.67 | 2.04 / 2.00 |
| Demo text | B | 165.1 / 162.2 | 165.9 / 163.0 | 0.222 / 0.222 | 1.27 / 1.25 | 1.66 / 1.56 | 2.08 / 1.98 |
| Demo text | C | 181.4 / 176.8 | 182.2 / 177.8 | 0.290 / 0.287 | 1.38 / 1.35 | 1.83 / 1.84 | 2.18 / 2.13 |
| Gallery surfaces | A | 302.2 / 314.7 | 303.3 / 316.5 | 0.867 / 0.877 | 2.34 / 2.35 | 2.70 / 3.30 | 3.36 / 3.48 |
| Gallery surfaces | B | 302.4 / 314.0 | 303.9 / 315.2 | 0.872 / 0.869 | 2.35 / 2.35 | 2.72 / 3.31 | 3.45 / 3.58 |
| Gallery surfaces | C | 319.8 / 330.8 | 321.3 / 332.0 | 0.932 / 0.939 | 2.47 / 2.49 | 2.87 / 3.38 | 3.58 / 3.61 |
| Gallery settings | A | 341.0 / 353.9 | 342.6 / 355.2 | 1.072 / 1.086 | 2.70 / 2.72 | 3.16 / 3.77 | 3.79 / 4.06 |
| Gallery settings | B | 340.4 / 341.5 | 341.9 / 343.2 | 1.077 / 1.072 | 2.71 / 2.69 | 3.14 / 3.22 | 3.77 / 3.87 |
| Gallery settings | C | 333.6 / 342.5 | 334.8 / 344.1 | 1.076 / 1.100 | 2.65 / 2.70 | 3.09 / 3.41 | 3.68 / 3.89 |
| Panel anchors | B | 114.3 / 118.3 | 1938.8 / 1938.8 | 0.230 / 0.229 | 16.10 / 16.10 | 16.25 / 16.18 | 16.31 / 16.23 |
| Panel anchors | C | 121.0 / 113.4 | 1939.5 / 1938.4 | 0.231 / 0.229 | 16.11 / 16.10 | 16.25 / 16.19 | 16.30 / 16.25 |
| Panel standard | B | 264.1 / 257.4 | 1943.3 / 1942.3 | 0.620 / 0.615 | 16.14 / 16.13 | 16.47 / 16.58 | 16.53 / 16.62 |
| Panel standard | C | 237.5 / 244.8 | 1943.8 / 1942.6 | 0.640 / 0.670 | 16.14 / 16.13 | 16.49 / 16.53 | 16.56 / 16.59 |
| Panel forms | B | 331.8 / 332.8 | 1946.5 / 1946.1 | 0.942 / 0.938 | 16.15 / 16.15 | 16.60 / 16.62 | 16.66 / 16.67 |
| Panel forms | C | 303.1 / 308.6 | 1946.5 / 1946.3 | 0.945 / 0.953 | 16.16 / 16.15 | 16.61 / 16.60 | 16.66 / 16.66 |
| Panel settings | B | 471.5 / 461.9 | 1954.0 / 1953.1 | 1.403 / 1.393 | 16.20 / 16.20 | 16.87 / 16.96 | 16.93 / 17.02 |
| Panel settings | C | 440.2 / 425.4 | 1954.4 / 1952.2 | 1.429 / 1.406 | 16.20 / 16.19 | 16.86 / 16.85 | 16.92 / 16.90 |

Compared with B, C used 9.9% / 9.0% more CPU on Text and 5.8% / 5.3%
more on Surfaces. Input was within 5% and Settings within 2%. On Settings
in C, p95 latency was 3.20 / 3.60 ms shrinking and 2.77 / 3.02 ms growing.
Installed median counts over one and two refresh periods were zero.
Window resizes can trigger immediate software swaps. These results say
little about physical presentation.

The panel instead paced near 16.1–16.2 ms per swap. Settings in C had
22.5 / 21 intervals above one period and median counts of zero above two.
The near-constant elapsed time masks substantial CPU differences.
Settings cost more than forms, with different content and wrapping.
No individual operation can be priced from that gap.

#### Retention and layout diagnostics

Across all 20 diagnostic processes, no monitored loader completed a new
load or destroyed its original item during resizing. Initial, peak and
final QObject counts were identical in the installed apps (1,356 / 1,616
for the demo and 3,612 / 4,336 for the gallery in B / C). The standard,
form and settings panels in C grew from 62, 101 and 150 to peaks of 65,
104 and 153 respectively and finished at those peaks. Counts include
initialization after first swap. Repeated interactive cycles check for
continued growth separately.

Over four traversals in C, Settings recorded 8,200 layout dimension
notifications and 80 line-count changes in the gallery, compared with
1,288 and 56 in the panel. The gallery also recorded 2,560 geometry
notifications on initially hidden items. These include hidden children
within controls. They do not establish that whole inactive pages rendered.
The Surfaces page recorded 800 path changes and 800 shape changes.
Screenshots at intermediate, narrow and restored sizes showed wrapping
and stable control placement.

#### What the profiles showed

The profiles below preceded the separator fix. The timing table above
uses the final build. Offscreen Callgrind runs around `QuickResize::measure`, including
warm-up, counted 1.005 / 1.030 billion instructions on Text and 2.973 /
3.155 billion on Surfaces (B / C). In C on Surfaces, drawing paths accounted
for 27.5%, glyph runs 16.4%, text size updates 6.3% and separator geometry
updates 4.3%. Adding SVG paths accounted for 0.31%. Inclusive costs overlap.
The profiles support investigating paint and layout together. They give
little reason to cache path strings.

A separate settings QML trace recorded 327 evaluations apiece for the
separator rectangle's visibility and two scale bindings, 162 for panel
content width and 62 for the settings row's implicit height. The trace
includes construction and warm-up. Changes in width and line count
explain why some of this work is necessary. Neither the trace nor the
notification counts identify equivalent values that can safely be skipped.

The 150% software comparison exposed stale pixels immediately below a
settings divider. A backing-store capture reproduced the discrepancy.
The gradient paints the stroke, but the rectangle's default opaque base
allowed Qt to skip repainting the adjacent row. A transparent base keeps
the existing gradient, color, thickness and alignment. This is a correctness
fix. No production performance change demonstrated a 5% CPU or elapsed
gain in both passes with p95, visual, interaction and retention checks
intact. Keep existing layouts, loaders and caches.

### P4.9 — Hardware-backed Wayland frame pacing and presentation

**Complete. P4.10 covers Quick Navigation scrolling.** The
95th percentile of request-to-presentation latency increased by about one
refresh period in both passes when HoloNight integration was enabled.
The increase appeared with Fusion and persisted with the HoloNight style.
Production behavior remained unchanged during P4.9.

The [presentation probe](sdd/wayland-presentation/README.md) at `19d5335`
ran on 2026-12-27 (local run `presentation-20261227-211124-258792`).
Labwc used native Wayland on DP-1 at 3840 × 2160, 59.997 Hz and 150%
scale with adaptive sync disabled. Each Qt 6.12.1 Quick process reported
OpenGL ES 3.2 on the GeForce GTX 1660 SUPER with driver 620.85.02.
Widgets used raster painting. Separate preflight traces matched 366
feedback requests to buffer-bearing commits.

All 60 matched rounds passed on the first attempt. Host idle was at
least 94.5% before rounds and 91.8% across measured launches. After one
warm-up cycle, each of 108 processes supplied 120 updates. All 12,960
were presented, with zero discards. All reported vsync, hardware clock
and hardware completion, none zero copy. Labwc returned zero refresh
sequence counters throughout. Multi-refresh intervals below are estimates
from timestamps and the 16,667,500 ns period. They cannot establish
counter-confirmed missed refreshes, device latency or photon latency.

#### Continuous workloads

A uses Fusion without integration, B adds HoloNight integration and C
also uses the HoloNight style. Each cell gives pass one / pass two.
Timings are medians of six independent process statistics per case in ms.
CPU covers the 120 updates across all process threads.

| Workload | Case | Median latency | p95 latency | p95 interval | CPU |
|---|---|---:|---:|---:|---:|
| Widgets list | A | 30.75 / 29.77 | 31.22 / 31.12 | 16.72 / 16.72 | 409 / 431 |
| Widgets list | B | 30.70 / 30.92 | 31.92 / 32.23 | 16.72 / 16.71 | 681 / 738 |
| Widgets list | C | 29.89 / 30.47 | 31.32 / 31.38 | 16.72 / 16.71 | 845 / 820 |
| Quick list | A | 30.90 / 30.90 | 31.34 / 32.59 | 16.75 / 16.74 | 257 / 252 |
| Quick list | B | 30.88 / 30.88 | 47.50 / 47.62 | 33.35 / 33.37 | 308 / 306 |
| Quick list | C | 30.87 / 30.89 | 47.61 / 47.62 | 33.37 / 33.37 | 441 / 445 |
| Gallery resize | A | 61.23 / 61.24 | 62.89 / 62.64 | 50.05 / 50.05 | 1966 / 1861 |
| Gallery resize | B | 61.25 / 61.23 | 62.61 / 62.43 | 50.04 / 50.04 | 2008 / 1945 |
| Gallery resize | C | 61.34 / 61.29 | 62.47 / 63.30 | 50.05 / 50.04 | 1910 / 1842 |

For Quick scrolling, pair each process p95 with its counterpart in the
same round before taking the median difference. Brackets give 95% paired
bootstrap intervals (5,000 draws, seed 20261224).

| Pair | Pass one, ms | Pass two, ms | Median paired change |
|---|---:|---:|---:|
| B−A | +16.07 [0.31, 16.22] | +14.98 [7.69, 17.01] | +51.3% / +45.9% |
| C−B | +0.09 [0.04, 0.23] | −0.01 [−0.73, 0.23] | +0.2% / approximately 0% |
| C−A | +16.24 [0.40, 16.31] | +15.10 [7.79, 16.29] | +51.8% / +46.3% |

B−A and C−A cleared the 5% rule with positive intervals in both passes.
The median share of intervals spanning multiple refreshes rose from
4.2% / 4.2% in A to 18.5% / 20.2% in B and 23.1% / 24.4% in C.
Request-to-swap p95 already rose from 2.38 / 2.29 ms in A to
17.79 / 18.06 ms in B and 18.32 / 17.94 ms in C. Start the follow-up
with A and B to isolate work or waiting before swap. The measurements
do not identify which integration path is responsible.

Widgets CPU increased substantially while presentation intervals stayed
near one refresh. Gallery resizing took about three refreshes per update
in all cases. Neither workload met the replicated presentation threshold.

#### P2 first interaction on hardware

For each offset, 12 fresh full-HoloNight launches per pass followed cache
warm-up. All 72 synthetic clicks landed within 0.18 ms of target. The
GUI handler held queued work for the remaining delay after the first
swap notification. These are controlled phases of one build. Values
are medians in ms for pass one / pass two.

| Offset | Input to swap | Input to presentation | First swap to Text presentation | Action CPU |
|---|---:|---:|---:|---:|
| 8 ms | 20.86 / 22.91 | 53.19 / 55.19 | 61.30 / 63.30 | 11.08 / 11.08 |
| 12 ms | 27.27 / 25.45 | 59.67 / 57.88 | 71.78 / 69.98 | 11.43 / 11.27 |
| 16 ms | 29.21 / 28.73 | 61.62 / 60.99 | 77.65 / 77.14 | 11.85 / 11.69 |

Moving input from 8 to 16 ms delayed Text presentation relative to the
first swap by a paired 13.84 / 14.61 ms. Input-to-presentation increased
by 5.83 [0.31, 10.84] / 6.65 [−1.29, 9.10] ms. The second interval
includes zero. Match launch phase in future comparisons. The hardware
data cannot attribute the historical P2 difference to an optimization.

Revisit [surface geometry](sdd/surface-resize/README.md) only if
representative workloads reveal a visible problem.

### P4.10 — Quick scrolling and delegate lifecycle

**Complete.** The demo now sets `cacheBuffer: 640` on the Navigation
ListView only (`d492079`). The fixed bound covers all 21 rows at the
measured geometry. Larger fonts can still require incremental buffering.
Reuse, model, typography, layout and interaction remain unchanged.

At baseline `6dc74f1`, the P4.9 Navigation traversal covered
374 / 500 / 584 logical pixels in A / B / C. Across 1,440 measured
updates per case, 5.1 / 19.2 / 23.3% exceeded 40 ms. Each coincided
with a slow swap. Repeatable positions near the beginning suggest a
cache boundary, but swap waiting could also explain the pattern.
The [experiment design](sdd/quick-scrolling/README.md) separates
geometry, delegate lifetime and render-stage timing.

#### Screening on 2026-12-27

Physical preflight validated Wayland associations. At `39b2dc6`,
diagnostics (`quick-scrolling-20261227-215338-191311`) and screening
(`quick-scrolling-20261227-215510-714425`) used the P4.9 desktop.
Every process had at least 94% host idle time. No round needed a retry.
All values below are exploratory medians of three fresh processes.
Estimated multi-refresh fractions use timestamps because Labwc returned
zero sequence counters. No measured updates were discarded.

| Traversal | A / B / C presentation p95 (ms) |
|---|---|
| G0 native | 32.43 / 47.51 / 47.62 |
| G1 fixed 374 px | 63.76 / 47.43 / 47.33 |
| G2 fixed 36 px rows and 200 × 172 viewport | 47.87 / 47.65 / 47.62 |
| G3 also Inter 12 pt | 47.62 / 48.36 / 47.66 |

A had the same traversal in G0 and G1 yet two G1 processes exceeded
63 ms p95. Treat travel-only results cautiously. With matched geometry,
the three cases clustered near 48 ms. Matching the font made little
difference. The native C and fixture V0 p95 differed by 0.02 ms.

| C policy | Presentation p95 (ms) | Estimated multi | Scroll CPU (ms) | Elapsed (ms) | Diagnostic private (KiB) |
|---|---:|---:|---:|---:|---:|
| V0 default 320 px | 47.60 | 23.53% | 453 | 2567 | 102180 |
| V1 reuse | 47.66 | 11.76% | 275 | 2334 | 97184 |
| V2 zero, control only | 31.03 | 0% | 631 | 2017 | 108972 |
| V3 640 px | 31.14 | 0% | 234 | 2017 | 97992 |
| V4 584 px | 31.29 | 0% | 232 | 2019 | 98356 |
| V5 640 px and reuse | 31.13 | 0% | 233 | 2017 | 97792 |

With the default buffer, all 86 of 360 measured updates over 40 ms
spent over 10 ms before synchronization (60), between render end and
swap (37), or both (11). Synchronization and rendering each stayed
under 0.5 ms. Diagnostics localized delays to outward steps 2–9 and
return steps 36–40 near cache replenishment. V0 created 66 delegates
and destroyed 52 including warm-up. V1 created 21 and reused 45 times.
V2 created 129 yet avoided the delays at higher CPU cost. The timing
implicates incremental buffering and frame pacing. Creation count alone
cannot explain the stalls. V3–V5 kept 21 rows live with no turnover.
V5 and V3 ranked first for confirmation. V5 had no reuse events.

All four eligible policies matched V0 across 192 offscreen Navigation
crop comparisons at four scales with both styles and native and 18 pt
text. Fusion already elided long labels at 18 pt. Pointer selection,
keyboard, highlight and scrollbar checks passed. In 100 forced layout
cycles, V0 returned to 14 live delegates and each candidate retained
21. The diagnostic memory samples include lifecycle instrumentation.

#### Confirmation

In `quick-scrolling-20261227-220044-467947`, each pass compared six
fresh processes per policy per case. V3 achieved C presentation p95
of 31.18 / 31.30 ms. The paired improvements were 34.70 / 34.64%,
with 95% intervals for the differences of [−17.16, −16.30] and
[−16.91, −16.34] ms. Both candidates had zero C discards and zero
estimated gaps. V5 minus V3 p95 differences had intervals of
[−0.23, 0.75] and [−0.60, 0.50] ms. Adding reuse showed no reliable
benefit. Select the single 640 px buffer for staged validation.

#### Final staged validation

The [profiling commands](performance.md#quick-navigation-scrolling-p410)
compared the saved installation from `6dc74f1` with the actual demo change.
The timing run `quick-scrolling-20261227-223520-226687` used six fresh
matched pairs per case per pass, reversing order for pass two. Host
idle remained above 92% per process. All rounds passed on the first
attempt. Each entry below shows pass one / pass two. Times are ms.
Intervals use 5,000 paired bootstrap draws with seed 20261224.

| Full HoloNight | Original | 640 px buffer |
|---|---:|---:|
| Request to presentation p95 | 47.59 / 47.57 | 31.17 / 31.17 |
| Median latency | 30.90 / 30.90 | 30.90 / 30.89 |
| Estimated multi-refresh intervals | 24.4% / 24.8% | 0% / 0% |
| Discarded updates | 0 / 0 | 0 / 0 |
| Scrolling CPU | 444.67 / 453.00 | 227.38 / 237.15 |
| Elapsed | 2542.78 / 2569.53 | 2018.04 / 2018.38 |

Paired p95 improved by 34.54 / 34.53%. The 95% intervals for optimized
minus original were [−16.58, −15.17] / [−16.55, −16.31] ms. All 12
optimized C launches individually met the 35 ms target. Labwc supplied
no usable refresh counters, so the zero estimated gaps cannot establish
counter-confirmed delivery. Fusion p95 improved by 28.70 / 30.82% in A
and 34.02 / 34.60% in B. Across cases the largest paired startup increase
was 4.89% (A, second pass). First opening increased by at most 1.10%.
No case exceeded the 5% regression limit.

Separate memory launches (`quick-scrolling-20261227-223215-973809`)
measured six pairs per case. Median paired private memory changes were
+180 / −240 / −3464 KiB for A / B / C. C median PSS fell from 146938 to
143397.5 KiB. These are whole-process measurements after scrolling.
They include allocator and rendering costs and do not isolate row size.
The single buffer change passed all gates. P4 is closed.

## P5 — Idle resources

**Complete. Retain the existing 200 ms monitoring.** See the
[measurement design](sdd/idle-resources/README.md) and
[profiling guide](performance.md#p5-idle-resources). The original staged
e845bc9 tree and rebuilt installation were byte-for-byte identical.

### Attribution

The [initial audit](performance-audit.md) found median idle CPU of
0.011–0.027%. P0 concurrent groups used 4.44 and 4.29 CPU seconds/hour.
P5 collected 153 samples across 51 offscreen configurations, each with three
fresh processes. Each process settled for 5 s before a 20 s observation.
The table shows median GUI-thread counts.
Dispatcher counts include one observation boundary.

| Scenario | Providers | 200 ms polls | Dispatcher signals | Frame swaps |
|---|---:|---:|---:|---:|
| Empty, shared without icons or idle watcher | 0 | 0 | 1 | 0 |
| Provider alone or after last icon destruction | 1 | 100 | 101 | 0 |
| Resource, named, deferred, missing or fallback, 1 or 100 icons | 1 | 100 | 101 | 0 |
| Two engines | 2 | 200 | 101 | 0 |
| Installed Widgets demo, A/B/C | 0 | 0 | 1 | 0 |
| Installed Quick demo or gallery, A/B/C, each | 1 | 100 | 101 | 0 |
| Quick demo or gallery with benchmark-only timer suppression, C | 1 | 0 | 1 | 0 |

Both Quick applications use shared components under Fusion. Each made
100 context and 100 artwork checks with zero image requests, revision
notifications or recurring rendering in the settled call probes. Syscall
traces showed 100 inotify reads per Quick application. The two-engine
case demonstrates that callbacks can share a dispatcher wake. No settled
binding starts appeared in the shared, resource, themed, deferred or
animated QML traces. The active animation control produced about 1,250
swaps while its inactive counterpart produced none. Revealing deferred
icons recovered their resolved name and caused two swaps.

The idle watcher trace showed no filesystem activity. Unrelated directory
activity, replacement, deletion, recreation and two symlink changes produced
six notifications and reloads with five effective changes. The ineffective
reload needs an external event. No persistent configuration cost emerged.

### Physical preflight

The P4.10 Labwc, DP-1, NVIDIA and Qt checks passed. A single C preflight
settled for 10 s and observed 25 s with a minimum one-second host idle
fraction of 89.6%. This checks feasibility only. The applications had
stable thread, descriptor and watch counts.

| Application | CPU s/h | Voluntary switches | Timeslices | Threads | Descriptors | Watches | Final private KiB |
|---|---:|---:|---:|---:|---:|---:|---:|
| Widgets | 0.009 | 1 | 1 | 4 | 16 | 122 | 21,448 |
| Quick | 1.542 | 125 | 125 | 7 | 51 | 2 | 82,424 |
| Gallery | 1.657 | 125 | 125 | 8 | 52 | 2 | 119,700 |

There were zero involuntary switches. The group rate of 3.21 CPU s/h
would amount to 25.66 CPU seconds over eight idle hours. Whole-system
C10 residency summed across CPUs was 321.93 s with 49,224 entries.
Package energy was restricted. Scheduler statistics were off, wakeup
fields absent and noninteractive authorization for restoration unavailable.
No setting changed. Neither a wakeup rate nor energy or battery savings
can be inferred from these observations.

A second read-only preflight confirmed the hardware and stable application
threads with scheduler statistics still off. Host idle stayed at or above
80.3% through settling and observation. Affinity and governors matched
the first preflight. The system manager, polkit and graphical agent were
available. An unprivileged transient service
ran its stop hook on pipe closure, timeout, startup failure, launcher
termination and abrupt collector death. These checks exercised cleanup
without changing scheduler statistics or measuring direct wakes.

### Calibrated physical baseline

At 72e3b95 the approved 12-minute window completed all six matched rounds
on the P4.10 desktop. Labwc used DP-1 at 3840 × 2160, 59.997 Hz, scale 1.5,
adaptive sync off, GTX 1660 SUPER driver 620.85.02 and Qt 6.12.1. Affinity
covered CPUs 0–15 with powersave governors. The transient service enabled
scheduler statistics from 0. Calibration counted 0 sleeping wakes and 20
synchronized wakes. The service exited successfully and an independent
check confirmed inactive state and a final setting of 0.

Each case ran Widgets, Quick and gallery together with 10 s settling and
25 s observation. Pass one used ABC, BCA, CAB and pass two CBA, ACB, BAC.
All 18 groups passed on the first attempt. Minimum host idle was 89.5%.
Thread identities, descriptor counts and watch counts stayed stable.
The table gives medians of three concurrent groups. A disables integration
under Fusion, B adds platform integration and C also enables the style.

| Pass | Case | CPU s/h | Direct wakes/h | CPU s/8 h | Direct wakes/8 h | C10 CPU s/25 s | C10 entries/25 s |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | A | 3.149 | 36,143 | 25.189 | 289,142 | 335.93 | 51,261 |
| 1 | B | 3.124 | 36,143 | 24.995 | 289,142 | 335.79 | 51,469 |
| 1 | C | 3.315 | 36,143 | 26.520 | 289,142 | 336.01 | 51,555 |
| 2 | A | 3.322 | 36,143 | 26.576 | 289,142 | 337.32 | 47,524 |
| 2 | B | 3.145 | 36,143 | 25.156 | 289,142 | 336.33 | 51,687 |
| 2 | C | 3.160 | 36,143 | 25.277 | 289,142 | 337.65 | 52,386 |

Hourly and eight-hour projections use unrounded rates. C10 totals sum
all CPUs across the whole host. Package energy was inaccessible. These
observations cannot establish energy savings or battery runtime.

Widgets recorded one wake per observation. Quick recorded 125 and the
gallery recorded 125 except for one C observation with 126. Median
within-round CPU differences for B minus A were +0.007 and −0.070 s/h.
C minus B gave +0.191 and −0.005 s/h. Neither increment approached the
0.5 s/h floor in both passes. Both wakeup differences were below 0.001/s
in magnitude. The recurring work is shared across integrations.

In two offscreen checks of identical installations, median fallback-only
refresh latency ranged from 201.6 to 210.1 ms synchronously and 201.0 to
211.6 ms asynchronously (12 pairs per mode per check). The first deferred
difference exceeded 5% and did not recur. All changes began immediately
after a poll. Live candidate pixel checks passed under Fusion and HoloNight
at 100%, 125%, 150% and 200%.

### Recoverable work and closure

Separate offscreen experiments compared the two Quick applications under
full integration with unmodified polling, the periodic artwork read omitted,
and the timer stopped. Each of two passes had three matched rounds with
5 s settling and 20 s observation. The table sums process CPU rates within
each group and takes the median within-round saving against the control.

| Pass | Control CPU s/h | Saving without artwork read, CPU s/h | Saving with timer stopped, CPU s/h |
|---|---:|---:|---:|
| 1 | 2.738 | 0.208 | 2.738 |
| 2 | 2.799 | 0.250 | 2.799 |

These diagnostic variants omit required behavior. Their savings describe
the work removed by suppression. Only the physical baseline measured direct
scheduler wakes.

- **I1** would need to establish that monitoring is unused. Both initial
  pages have live HnIcon requests bound to HnIconProvider.themeRevision.
  Resource paths alone cannot exclude revision observers. Stopping the
  timer also loses unsignaled QIcon fallback and search-path changes.
- **I2** has no duplicate provider to consolidate within either application.
  The two active timers belong to different processes.
- **I3** leaves the 200 ms context check in place. Even omitting the artwork
  read entirely saved less than 0.5 CPU s/h in each pass, before accounting
  for an event-driven replacement.

Retain **I0**. No safe candidate met the advancement criteria, so no
candidate installation or second desktop window was needed. Production
behavior is unchanged. Projected eight-hour savings are zero CPU seconds
and zero scheduler wakes.

## P6 — Object lifecycle

The [lifecycle study](sdd/object-lifecycle/README.md) measured 13,500
installed application cycles and extended Widgets and Quick for another
36,000. Both applications settled below the 256 KiB per 100 cycles
screen in both passes. The gallery's 62 additional descendants were 61
animations and one overlay attachment created on first use. The disposable
fixtures released their tracked owners, and icon cache pressure demonstrated
eviction within the existing capacities. Keep the current implementation.

### Roadmap outcome

P0 established matched installed controls. P1 preserved startup style
selection after the dependency split changed a late Quick load. P2 reduced
repeated control creation costs through instance-local palette reuse.
P3 reduced private memory by compacting SVG buffers. P4 improved Navigation
frame pacing with the 640 px buffer. P5 retained monitoring to preserve
invalidation, and P6 found no repeatable ownership defect warranting a fix.

Track Quick navigation CPU time and isolated private dirty memory spikes
with the [lifecycle runner](performance.md#object-lifecycle-and-long-sessions-p6).
Revisit startup discovery only with a design that preserves late style
selection. Reconsider idle monitoring if an alternative can observe
unsignaled changes at lower measured cost.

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
