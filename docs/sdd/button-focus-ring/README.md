# Standard Button focus ring

Keep the existing Button. It constructs a hidden ring for every instance. A
synchronous Loader in the experiment owned the ring for the duration of enabled visual
focus. Qt can retain the original background after customization, so the
Loader also checked that its rectangle is still the current background.
Each focused button paid for one local creation. Releasing it on blur avoids
retaining a ring for every button visited. No public property changes.

The candidate Loader fills the rectangle and stays outside tab navigation and the
accessibility tree. FocusRing retains its focus width and theme bindings.
Its radius follows the rectangle's semantic radius and its contrasting edge
uses the effective highlighted foreground. Neither the Loader nor the ring
participates in implicit sizing.

## Measurement

On December 22, 2026, we compared 02b5353 plus the same benchmark fixture with
the lazy version using Qt 6.12.1, RelWithDebInfo, i9-14900HX and offscreen
software rendering at scale 1. For each isolated install, follow the
[profiling guide](../../performance.md) with two controls runs, rendering,
memory, appearance and startup. Compare matching runs with `task perf:compare`.
Collect native and QML traces separately before replacing the installation.

Times are milliseconds. Cells show median / nearest-rank p95 / maximum.
For five fresh processes p95 is also the maximum and appears once.
Warm focus rows pool 990 moves. Startup uses 30 processes. The Fusion
columns show the control measurements from each installation.

| Workload | Fusion before | Eager | Lazy | Fusion after |
|---|---:|---:|---:|---:|
| Create, 100, run 1 | 27.018 / 27.890 | 32.131 / 36.025 | 29.041 / 29.073 | 23.634 / 25.212 |
| First frame, 100, run 1 | 54.044 / 61.112 | 62.201 / 74.658 | 51.972 / 53.989 | 41.966 / 43.408 |
| Private MiB, 100, run 1 | 23.875 / 29.836 | 35.340 / 35.395 | 31.359 / 31.402 | 27.266 / 27.293 |
| Create, 1,000, run 1 | 57.930 / 62.234 | 130.954 / 135.621 | 113.531 / 121.457 | 57.153 / 59.951 |
| First frame, 1,000, run 1 | 97.570 / 107.676 | 207.807 / 216.548 | 169.568 / 179.217 | 96.422 / 102.523 |
| Private MiB, 1,000, run 1 | 61.277 / 67.258 | 95.457 / 101.410 | 89.969 / 90.020 | 64.648 / 64.668 |
| Create, 100, run 2 | 23.309 / 41.067 | 34.340 / 38.367 | 29.044 / 29.879 | 23.847 / 24.152 |
| First frame, 100, run 2 | 42.110 / 76.644 | 58.566 / 69.315 | 54.252 / 57.569 | 43.030 / 45.786 |
| Private MiB, 100, run 2 | 29.836 / 29.875 | 35.352 / 35.402 | 31.355 / 31.371 | 27.258 / 27.293 |
| Create, 1,000, run 2 | 58.662 / 59.746 | 131.210 / 135.880 | 114.656 / 117.918 | 58.207 / 61.337 |
| First frame, 1,000, run 2 | 99.206 / 103.333 | 208.212 / 217.973 | 173.636 / 180.507 | 96.834 / 101.246 |
| Private MiB, 1,000, run 2 | 67.238 / 67.273 | 101.438 / 101.480 | 89.977 / 90.031 | 64.645 / 64.680 |
| Initial step | 0.726 / 0.798 | 0.791 / 0.816 | 0.891 / 0.968 | 0.773 / 0.794 |
| Initial frame | 2.934 / 3.044 | 0.836 / 0.871 | 1.037 / 2.158 | 2.068 / 3.022 |
| Warm step | 0.085 / 0.126 / 0.344 | 0.085 / 0.136 / 0.256 | 0.072 / 0.109 / 0.256 | 0.020 / 0.038 / 0.216 |
| Warm frame | 5.567 / 5.786 / 6.200 | 5.535 / 5.788 / 6.654 | 5.293 / 5.417 / 5.608 | 5.192 / 5.321 / 5.599 |
| Single button startup | 36.015 / 52.654 / 61.894 | 42.114 / 50.172 / 60.179 | 40.437 / 46.248 / 46.852 | 35.581 / 39.576 / 39.829 |

## Results

Median creation of 1,000 buttons improved by 13.3% and 12.6%. Both runs also
improved 100-button creation and 1,000-button first frame. Private memory
decreased, though Fusion varied by several MiB too. All four absolute
advisory targets remain out of reach. From lifecycle cycles 5 to 25, median
retained private memory stayed at 32 KiB for 100 buttons. Popup retention
moved from 48 to 56 KiB with the same 68 KiB maximum. Changed appearance
propagation moved from 93.96 to 98.99 ms. Unchanged propagation moved from
0.185 to 0.205 ms.

In separate 100-button QML traces, binding events fell from 7,301 to 4,901,
creation events from 1,908 to 1,607 and JavaScript events from 7,701 to
5,101. Fusion repeated 2,903, 1,307 and 3,503 respectively. The native
1,000-button profiles sampled 299 and 261 performance-core events.
Inclusive CPU shares for `QQmlObjectCreator::finalize` were 21.1% and 25.7%,
and for `ControlPalette::colors()` 13.2% and 11.9%. These short, overlapping
profiles suggest that QML finalization and remaining palette reads still
contribute materially to creation cost.

Each full focus traversal completed all 199 moves with zero net change in
the window's QObject descendant count after deferred deletion. This count
alone cannot establish the lifetime of Loader items. The focused tests
verify focus ownership across Tab and Backtab
and sample the first rendered frame without polling for the ring.

## Decision

**Reject the Loader.** The acceptance limit was less than 1 ms additional
p95 time from focus assignment through the next frame. First focus exceeded
that limit in the original comparison and the candidate repeat (2.625 ms
p95). To distinguish a slow sample from a repeated effect, we ran the same
199-step fixture in 30 more fresh processes per implementation, candidate
first, then rebuilt and staged the baseline.

| Repeat, ms, median / p95 / maximum | Eager | Lazy |
|---|---:|---:|
| Initial assignment | 0.778 / 0.838 / 0.860 | 0.893 / 0.995 / 1.061 |
| Initial frame | 0.838 / 0.897 / 0.919 | 1.105 / 2.555 / 2.914 |
| Warm assignment | 0.084 / 0.121 / 0.324 | 0.285 / 0.359 / 0.676 |
| Warm frame | 5.530 / 5.727 / 6.100 | 5.803 / 6.013 / 6.391 |

The additional median synchronous work stayed below 0.5 ms. Warm frame
p95 rose by 0.286 ms, but first frame p95 rose by 1.658 ms. Offscreen
swap timing includes event scheduling. It cannot isolate Loader CPU cost
or predict desktop latency. The candidate passed the focused dark and
light rendering checks at 1× and 1.25×, including deferred ring destruction.
Keep the benchmark and behavioral tests with the original Button. Other
controls and alternative designs remain outside this experiment.
