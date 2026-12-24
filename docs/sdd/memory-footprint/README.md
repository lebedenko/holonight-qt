# P3 desktop memory footprint

**Accepted.** Compact the SVG bytes retained by the artwork cache. In two
passes the three installed applications together saved 6.66 and 9.41 MiB
private and 6.68 and 10.03 MiB PSS. These are local measurements on a
machine with transparent huge pages enabled. Start [P1 application startup](../../performance-roadmap.md#p1--application-startup)
next. Keep platform discovery replacement suspended.

## Measurement contract

The [P0 baseline](../desktop-performance-baseline/README.md) found a recurring
cost across Widgets, Quick and the controls gallery. P3 keeps the same
RelWithDebInfo applications, read-only dark appearance, shape scale 1.0,
inherited affinity and three configurations. A uses Fusion without the
platform theme, B adds the platform theme and C switches to HoloNight.
Both Quick applications import Core and Controls even in A.

On December 24, 2026 the local host ran Qt 6.12.1 on an i9-14900HX, Hyprland,
DP-3 at 59.997 Hz and DPR 1.5, Intel Mesa graphics for Quick and raster
Widgets. The power profile was balanced with the powersave governor.
The [profiling guide](../../performance.md#desktop-memory-footprint) gives the commands.
Evidence is local under `build/perf/`.

| Run | Purpose |
|---|---|
| `footprint-20261224-101217-583233` | Synthetic probes, heap stacks and separate native retention samples |
| `footprint-20261224-103344-783365` | A/B/C attribution at 179673d |
| `footprint-20261224-122459-016668` | Matched comparison of 179673d with the resolver and test changes committed as 6bd62da |
| `diagnostics/follow-153931` inside the comparison | Two additional passes for variable interactions |
| `p3-icon-pairs-154603` | Matched synchronous and asynchronous icon fixtures |

D1 runs each application alone. D2 launches all three concurrently as in W7.
The driver rotates ABC over three fresh rounds per scope and reverses order
in pass two. Each observation settles for 10 seconds, samples, idles for 60
seconds and samples again. Each checkpoint reads all rollups before the
detailed mappings. The idle CPU interval excludes mapping reads. A separate
W1 preflight validates style, renderer and DPR. Read-only Hyprland client
inspection records actual uninstrumented geometry and output. No generic
probe runs inside the idle applications.

Private is Private_Clean plus Private_Dirty. Sum per-process private and
PSS within each group before differencing. Shared clean and dirty and RSS
are diagnostic and can count a physical page more than once. The kernel's
Anonymous and AnonHugePages fields overlap the mapping categories. Classify
each mapping once by its name, retaining its header, path and counters.
Only explicitly labelled stacks are identifiable. Anonymous regions can
also contain thread stacks, allocator arenas or graphics storage.
The rollup is authoritative. Flag gaps beyond 64 KiB of sequential sampling
variation, allowing up to an additional KiB per resident mapping for
truncated PSS. Both full runs had zero flags. All rounds and outliers remain
in the evidence. Paired medians need not add across rows or columns.

## Attribution

Concurrent end-of-idle paired differences in KiB. Each cell gives pass 1 / pass 2.

| Difference | Private | Private clean | Private dirty | PSS |
|---|---:|---:|---:|---:|
| B minus A | 3324 / 6788 | 152 / −188 | 3000 / 6976 | 4390 / 9272 |
| C minus B | 11908 / 9644 | 336 / 504 | 11572 / 9016 | 14218 / 11909 |
| C minus A | 14636 / 15504 | 544 / 316 | 14092 / 15020 | 18148 / 17208 |

| C minus A mapping class | Private | PSS |
|---|---:|---:|
| Heap and anonymous regions | 10192 / 11556 | 10192 / 11556 |
| HoloNight binaries and plugins | 480 / 436 | 3492 / 3463 |
| Qt Quick, QML and identifiable engine mappings | 2992 / 2928 | 1722 / 1664 |
| Other Qt | 0 / −16 | 131 / 102 |
| Graphics | 560 / 108 | 1818 / 41 |
| Fonts and mapped assets | 32 / −64 | −327 / −393 |
| Remaining files and special mappings, excluding labelled stacks | 384 / 400 | 967 / 699 |

| C minus A application | Isolated private | Concurrent private | Isolated PSS | Concurrent PSS |
|---|---:|---:|---:|---:|
| Widgets | 8588 / 8196 | 7020 / 6940 | 12756 / 12601 | 9650 / 9651 |
| Quick | 4852 / 8900 | 5864 / 8308 | 4928 / 9033 | 5661 / 7981 |
| Gallery | 5708 / 5116 | 1900 / 2208 | 5429 / 4787 | 1507 / 1604 |

Isolation changes both tiling and page sharing. In particular the gallery's
isolated increase includes 852 / 872 KiB private clean versus −68 / −180
concurrently. File sharing alone cannot establish an allocation saving.

## Diagnostics and candidate choice

Five fresh offscreen software processes per synthetic case measured launch
stages (D3), control scaling (D4) and cache population (D5). Values below
are median private / PSS in KiB. These diagnostics overlapped local checks,
so use them for attribution only. Shared icon controls were compared under
B and C because they explicitly require the provider.

| Boundary | A | B | C |
|---|---:|---:|---:|
| GUI application | 1988 / 4398 | 4080 / 8232 | 4076 / 8216 |
| Widgets application | 2340 / 5883 | 4424 / 9718 | 4516 / 9914 |
| Quick application | 3540 / 7560 | 4112 / 8370 | 4108 / 8322 |
| Quick engine | 4660 / 9273 | 5240 / 10041 | 5236 / 10043 |
| Empty window | 7780 / 13462 | 8376 / 14344 | 8388 / 14297 |
| One button | 17776 / 25069 | 18952 / 27588 | 21556 / 30196 |
| 100 buttons | 19444 / 26907 | 20032 / 28888 | 25568 / 34412 |
| 1,000 buttons | 57716 / 65159 | 58264 / 67005 | 122688 / 131538 |
| Repeated popup | 18648 / 25990 | 19188 / 27801 | 21716 / 30419 |
| Repeated icon | — | 29800 / 36665 | 30972 / 37916 |
| Distinct icon colors | — | 31116 / 37991 | 30228 / 37161 |

* Quick style and palettes have substantial incremental cost. The C fixture
  counted one ControlPalette per button. At the rendered boundary Massif
  reported median retained heap of 8.22 versus 7.98 MB for one button and
  17.19 versus 11.76 MB for 100 (C versus B). One 100-button stack attributed
  2,323,200 bytes to map nodes under ControlPalette. Installed C snapshots
  at the first W8 barrier showed 691,152 and 2,073,456 bytes in the corresponding
  Quick and gallery map insertion stacks. Those totals include live QML
  copies. The safely shareable fraction is unknown. Preserve the
  [per-instance cache](../control-palette-cache/README.md), role overrides,
  resolve masks, notifications and engine isolation. Revisit under P2.
* Platform integration has a fixed cost, especially for Widgets. Concurrent
  B minus A Quick/QML mappings contributed 252 KiB private and 1017 / 1020
  KiB PSS. The much larger total B minus A also includes anonymous storage.
  There is no demonstrated compatible 2 MiB recovery from linkage alone.
  Retain the [discovery decision](../platform-discovery-affinity/README.md).
* GDB read actual image-provider counters at teardown. A hundred repeated
  requests retained one 1,024-byte image. A hundred distinct colors retained
  100 images totalling 102,400 bytes. Neither supports cutting the 16 MiB
  image limit. The resolver's path, theme and index limits likewise give no
  measured savings. The separate source artwork cache was the exception.
* Graphics PSS varied between passes and private cost stayed below the
  target. Driver and compositor ownership make rendering changes risky.

D6 sampled five native W8 processes per application and case at cycles
0, 5, 25 and 50. Median private growth from cycle zero in C was
732 / 932 / 1920 KiB for Widgets, 8212 / 10376 / 10504 for Quick and
3252 / 4412 / 4284 for the gallery. Initial population dominates Quick.
Private growth alone cannot establish a leak. A failed overlapping menu
attempt was excluded from diagnostics and W8 was collected anew without
other window workloads.

## Selected change

Massif found 4 MiB in Quick and 12 MiB in the gallery under
`assetAt → readFile → QIODevice::read` in both B and C. This cost also
affects shared controls under Fusion. It cannot all be assigned to C minus A.
A bounded 1 MiB plus one byte read could reserve 2,097,134 bytes per tiny
SVG. The 32 MiB artwork cache charges payload size and implicitly shares
the allocation with callers. The regression fixture held 870 bytes.

In five additional native GDB runs with address randomization enabled,
counting present pages across those buffer ranges at the start of W8 gave
medians of 515 Quick and 523 gallery pages. The payloads were two and six
SVGs of 184–291 bytes. With 4 KiB pages, the recoverable estimate was about
4 MiB across the Quick programs. These ranges can include other data in
boundary pages. The kernel had transparent huge pages set to always.

Call `QByteArray::squeeze()` once on a nonempty SVG cache miss before
sharing the data. It may reallocate on a miss. Hits, raster assets, bounds,
hashing, invalidation, cache costs and public interfaces are unchanged.
The same native check found two and six resident pages in every candidate
run. The focused test verifies the cached capacity, identical bytes and
stable revision. It failed before the change and passed afterward.

## Matched acceptance

The baseline was staged before editing production code. Both installations
used the same profile configuration, compiler, Qt, sources for the applications
and probe binaries. Only the platform theme and Core QML plugin hashes
changed, both consumers of the static icon resolver. A and B preflight
checked compatibility. Each C pass excluded one warm-up pair per scope
and measured eight matched rounds in balanced order, reversed in pass two.
Intervals use 5,000 fixed-seed resamples of complete paired rounds.
Savings are baseline minus candidate in KiB. With eight rounds the
nearest-rank p95 equals the maximum. SD is population standard deviation.

| Pass | Metric | Median | Relative | 95% interval | p95 and max | SD |
|---|---|---:|---:|---:|---:|---:|
| 1 | Private | 6822 | 3.58% | 5272–10732 | 14260 | 3048 |
| 1 | PSS | 6837 | 2.41% | 5257–10684 | 12972 | 2733 |
| 2 | Private | 9638 | 5.00% | 5884–11144 | 12096 | 2531 |
| 2 | PSS | 10270.5 | 3.59% | 5978–11017 | 11323 | 2391 |

Both metrics cleared 2048 KiB in each pass and all lower bounds exceeded
zero. Private clean savings were −84 / −86 KiB, dirty 6888 / 9702 KiB.
Anonymous huge pages fell by 6144 / 7168 KiB. The larger group effect also
includes Widgets and allocator layout. Do not extrapolate exact savings
to other allocators, kernels, displays or artwork. Candidate group medians
were 183250 / 183578 KiB private and 276706.5 / 276960 KiB PSS. Compared
with the separate earlier A medians this leaves roughly 7–9 MiB private
and 10–11 MiB PSS above Fusion. That comparison is descriptive and unpaired.

| Application | Concurrent private saved | Concurrent PSS saved | Isolated private saved | Isolated PSS saved |
|---|---:|---:|---:|---:|
| Widgets | 1760 / 2080 | 1121 / 2107 | 2194 / 1602 | 2102.5 / 2094.5 |
| Quick | 2946 / 3792 | 2959 / 3815 | 2234 / 1586 | 2142.5 / 1477.5 |
| Gallery | 3986 / 2712 | 4049 / 2717 | 2700 / 3944 | 2694.5 / 3922.5 |

### Regression review

* Each build and pass ran 20 W1 launches per app, five W4 processes with
  ten sequences, three W8 processes with 50 cycles and full P0 W2, W3 and
  W5 repetitions. W6 resize was smoke-tested. No resize logic changed.
  Neither first frame, usable window, launch CPU, mean action latency nor
  CPU time per sequence regressed over 10% in both passes. The largest
  W1 first-frame increase was 6.98%. W4 Widgets used a higher CPU percentage
  over a shorter elapsed interval while CPU time per sequence fell 16% / 27%.
* Individual timings were noisy. Quick W2 window creation had paired
  increases of 10.1% / 40.0% with intervals crossing zero. Gallery W3 page 2
  and Quick W4 selection CPU had increases over 10% comparing separate
  medians, with opposite paired directions between passes. Two additional
  ordered passes repeated these cases and Widgets W3, W4 and W8 without
  dropping any original rounds. The window, page and selection effects
  did not repeat consistently. **Watch Widgets tab 3 tail latency**.
  W8 median within-process p95 rose from 6.10 to 8.26 and 6.05 to 7.15 ms,
  then 5.39 to 7.43 and 6.77 to 7.30 ms on follow-up. Median tab latency
  stayed within 10% in all four passes. Track the tail under P4.
* No W5 frame budget deteriorated by over two percentage points in both
  passes. W7 paired idle CPU rose 0.0043 / 0.0008 percentage points.
  Scheduler timeslices rose 0.117 / 0.050 per second. Direct wakeup counts
  were unavailable. Objects, windows, threads and descriptors at cycle 50
  matched cycle 5 in every matched W8 process.
* Both `task perf:icons` runs exercised the resolver and image fixtures.
  Background work made those timings unsuitable for comparison. In two
  separate matched five-process checks synchronous icon frame medians
  changed from 90.8 to 81.7 and 91.7 to 82.9 ms. Async changed from 99.1
  to 92.3 and 96.5 to 99.1 ms.

Local verification included 73 Python benchmark tests, the profile build,
native and 1.25 offscreen footprint and desktop smoke suites, focused
CTest, all 116 native tests, container acceptance and integration including
100 runtime tests. The initial sandbox blocked private D-Bus sockets.
Reruns with local socket access passed. An ad hoc icon test invocation
inherited the user's dark icon selection. The configured CTest environment
passed. Both full reports regenerated with identical JSON and Markdown
hashes. No release, publication or coordinated installation was performed.
