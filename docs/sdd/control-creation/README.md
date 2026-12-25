# P2 control and icon creation

## Candidate selection

Before candidate measurement, select instance-local HnIconPalette caching.
The unmodified ButtonsPage took about 54 ms to create with HoloNight.
Four separate offscreen instrumented processes spent 4.15–4.22 ms in
925 getter calls including 532 default palette and map builds. ControlPalette
spent 0.76–0.78 ms across 558 reads and 93 computations. Callgrind attributed
36.1 million inclusive instructions to icon palette reads, 9.0 million to
provider requests and 5.3 million to control palette reads. These costs
overlap with their callers. Reducing repeated palette work has the largest
measured opportunity without changing request identity, scheduling or artwork.
The trade-off is one retained map and default palette per completed icon that
reads colors. Check live and retained memory, synchronous notification reads
and exact pixels before accepting.

## Method and boundaries

Use the [profiling guide](../../performance.md#control-and-icon-creation).
Start from e476b9b, Qt 6.12.1 RelWithDebInfo, Labwc 0.20.3, GTX 1660 SUPER
620.85.02 and DP-1 at 3840 × 2160, 59.997 Hz and 125%. Freeze the original
installation before changing code. Check installed executables, libraries,
QML and module descriptors and verify loaded library origins in every
process. The two comparison stages differ only in libholonight_core_qml.so.
Use one probe per comparison and identical generated fixtures. Fusion retains
the platform theme and shared controls. No live switching during timing.

Copy ButtonsPage.qml unchanged. The clock around beginCreate, parenting,
sizing and completeCreate includes binding and completion work. Engine and
compile times are separate. First swap and the additional swap after checking
images are cumulative from probe entry. A 960 × 720 window stays alive
through 25 fresh instances of the compiled page. Only the initial observation
requires both swaps. The repeated statistic is the median of cycles 2–25,
including neither teardown nor the next cycle's setup. Count visual items,
fixture markers and loaded images separately. The shared button fixture has
one subject and one nested button icon per instance. Check new popup open
and same-instance reopen synchronously with transitions disabled. Capture
live memory and retained private and proportional memory after draining
deferred deletion at cycles 1, 13 and 25. Count remaining window descendants
as a local retention check. This does not enumerate all process allocations.

One process contributes one observation. Each build gets one excluded prime
per style, page and pass. Alternate order across 20 pairs and reverse order
in pass two. Report the median of paired percentage reductions and percentile
intervals over 5,000 fixed-seed resamples of pairs. Require ≥5% initial
creation improvement under HoloNight in each pass above same-build noise,
with both intervals above zero. Reject repeated regressions over 5% in
creation, frame, ready, installed usable time or memory, sustained additional
growth or any correctness failure. Investigate repeated CPU, first input
and p95 regressions over 10%. Keep the existing focus ring, platform startup,
ControlPalette, renderer cache and async request behavior.

## Attribution

Separate offscreen profiles of one mixed page recorded 781 creation,
2,434 binding and 2,465 JavaScript ranges. These include nested ranges.
Callgrind counted 12 completed icon palettes, 25 change signals, 27 requests,
nine provider image calls and nine SVG recolor/render calls. The first frame
contained 11 active images with seven distinct sources. These are different
stages, including intermediate bindings and hidden content. For 100 named
icons there were 300 exact lookups, 290 hits and ten misses, 35 provider
image calls and 35 SVG renders. The filesystem trace still included 688
lines mentioning fixture actions. Provider caching already avoids most
render work. Changing resolver invalidation would risk stale artwork.

For native attribution, time the body of each palette getter with steady_clock
in separate diagnostic copies, counting reads at entry and computations
at map construction. Never use these modules in the paired runs. A 100-row
shared list with icons spent about 26.5 ms in icon colors versus 5.0 ms in
control colors. The latter already reused results for 2,700 of 3,250 reads.
The candidate reuses the default palette by appearance revision and the
implicitly shared map by application key and resolve mask. Local changes,
source replacement or loss and existing notifications clear the map before
bindings run. Reading the revision also covers synchronous reads before
paletteChanged. Shape changes can lazily rebuild identical values. There
is no new public API, watcher or cross-instance cache.

## Mixed page

Same-build paired median reductions were −0.38% and +0.34%. The independent
candidate runs measured the following initial creation results.

| Style and pass | Baseline ms | Candidate ms | Paired reduction | 95% interval |
|---|---:|---:|---:|---:|
| HoloNight 1 | 54.17 | 51.35 | 5.04% | 4.02–5.50% |
| HoloNight 2 | 54.33 | 51.41 | 5.38% | 4.92–5.84% |
| Fusion 1 | 48.41 | 46.85 | 3.25% | 2.98–3.77% |
| Fusion 2 | 48.68 | 47.25 | 3.03% | 2.15–4.04% |

Both HoloNight lower bounds exceed zero. Neither establishes a guaranteed
5% saving. Repeated creation fell 22.35% and 22.00%. First swap improved
1.09% and 1.72%, and ready swap improved 1.68% and 2.29%.

## Installed applications

P1 matched W1 compared 492 launches including primes. Positive numbers
below mean faster usable windows.

| App | Cold reductions | Warm reductions |
|---|---:|---:|
| Widgets | −0.04%, 2.93% | 0.65%, −1.39% |
| Quick | 2.93%, 3.22% | −0.61%, 2.66% |
| Gallery | 9.44%, 9.41% | 9.95%, 7.88% |

Warm Quick first interaction slowed 20.71% and 19.28%, with p95 up
18.80% and 20.43%. The action waits for a swap after input. Median input
started 9.72 and 7.98 ms after first swap versus 15.40 and 15.19 ms.
It took 15.70 and 15.73 ms versus 13.00 and 13.23 ms. Action CPU fell
from 9.30 and 9.12 ms to 8.28 and 8.23 ms. First swap to completion
also fell from 28.62 and 28.49 ms to 25.56 and 23.94 ms. This is consistent
with a shift in input timing within a refresh interval. Investigate input
at controlled frame offsets in P4. No installed usable-window or memory
regression reached the rejection threshold.

## Other workloads

Paired median reductions in percent for passes one and two. Negative
values indicate slower creation. Each row is a separate native run.

| Fixture | Initial HoloNight | Initial Fusion | Repeated HoloNight |
|---|---:|---:|---:|
| empty | -3.32, -3.04 | 1.05, -0.14 | -2.76, 0.45 |
| rectangles | -0.25, -0.62 | 1.20, 0.98 | -1.29, 7.51 |
| surface | 0.14, -0.56 | 0.71, -0.38 | 0.47, -0.46 |
| menu | 1.05, 1.77 | 0.61, -0.16 | 29.80, 28.87 |
| dialog | 0.69, 0.31 | 0.39, -0.31 | -0.60, -0.61 |
| card | -0.58, 0.73 | -1.17, 1.14 | -0.49, 0.93 |
| tool | -0.01, 0.12 | 0.14, 0.00 | -0.64, -0.26 |
| buttons100 | -0.26, -0.34 | -0.77, 0.32 | 0.72, -0.48 |
| shared | 32.81, 33.30 | 32.72, 32.28 | 36.24, 36.01 |
| sync | 41.30, 41.29 | 41.91, 41.76 | 45.46, 45.39 |
| async | 39.34, 39.41 | 39.74, 39.61 | 42.52, 42.68 |
| named | 38.42, 37.87 | 37.87, 37.96 | 45.11, 45.10 |
| namedAsync | 40.84, 41.28 | 40.66, 40.68 | 44.24, 44.62 |
| delegate | 29.76, 30.10 | -0.15, -0.05 | 35.21, 34.93 |
| delegateIcon | 23.87, 23.42 | -0.14, -0.41 | 27.31, 27.40 |
| list | -0.64, 0.19 | -0.53, 1.02 | -0.03, -0.01 |
| listIcon | 20.36, 21.41 | 21.57, 21.37 | 24.26, 24.63 |
| buttons1000 | 0.08, -0.26 | 0.99, -0.41 | 0.29, 0.23 |

No repeated creation, first swap, ready swap, private memory or PSS
regression exceeded 5%. Standard ItemDelegate constructs an HnIcon even
without artwork under HoloNight. HnListDelegate only loads the leading
component when supplied. This explains why the two plain rows differ.

Teardown has a cost. Repeated destruction of 100 named asynchronous icons
rose from 1.61 to 1.75 ms and 1.58 to 1.71 ms under HoloNight. Fusion
showed a similar increase. Draining deferred events after repeated bundled
asynchronous icons added 11–20 µs. Initial destruction of those icons under
Fusion increased from 2.19 to 2.36 ms and 2.31 to 2.59 ms. Initial drain
p95 increased in both passes on the empty and menu pages by at most 29 µs.
Fusion named async drain p95 rose from 17 to 504 µs in the first pass and
19 to 23 µs in the second, while medians stayed near 14 µs. These tail
changes were confined to teardown. Carry them into P6.

## Retention and decision

Shared buttons retained about 3 MiB less private memory immediately, but
added about 260 KiB more than baseline between cycles 1 and 25. Extra
growth slowed to 22–24 KiB between 13 and 25. Synchronous and named async
icons also showed small late differences. Extend the same native probe
to 250 cycles, sampling every 25. Both icon fixtures ended below baseline.
Shared buttons still showed about 20 KiB per 25 cycles. The probe itself
appends a JSON object per cycle, so repeat twice in reversed order with
500 cycles, first retaining only sampled rows, then streaming intermediate
readings to stderr and keeping only the last row. Sparse recording left
12 KiB of candidate growth from 250 to 500. With constant-size recording
both candidate processes had identical private memory and PSS at 250 and
500 (239,888/261,124 and 240,032/261,238 KiB respectively). One window
descendant remained throughout, as in baseline. No new sustained growth
was evident. Keep the raw measurements local under `build/perf/`.

Accept the instance-local cache. The mixed-page threshold was met in both
passes and the regression checks passed. The same-build and mixed comparisons
used one probe binary. Subsequent comparisons used a rebuild with an added
named-artwork check, popup capture while open and safer window teardown.
Each pair used identical probe binaries. All 19 workloads completed in both
styles (3,192 processes including primes). All 76 offscreen image pairs
matched byte-for-byte at 1× and 1.25×. Native smoke, 87 benchmark tests,
focused palette, icon and QML tests, `task test` (116), `task check` and
`task check:integration` (including 100 Release tests) passed. Coverage includes
Fusion, appearance reloads, disabled and transparent colors, provider URLs,
artwork revisions, accessibility and focus. No application or configuration
changes. P4 interaction is next.
