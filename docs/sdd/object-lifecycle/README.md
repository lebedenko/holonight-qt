# P6 — Object lifecycle and long-session retention

## Decision and scope

Start with the installed applications at `9ac04d4`. A production correction
requires a repeatable installed symptom, an ownership explanation in isolation
and a regression test. Keep the existing behavior when attribution is uncertain.
No live switching, physical desktop automation or production instrumentation.

## Measurement contract

`task perf:lifecycle` runs a private Labwc session under D-Bus, with a fresh
home and runtime directory, Pixman, Qt software rendering and one 2400 × 1620
output at 150%. The session child controls lifetime. The parent checks a
success marker because compositor exit alone cannot prove completion.
Use Dark and shape scale 1 throughout.

P6 reuses the W8 actions. The desktop plugin keeps only the current cycle,
skips frame history and blocks for acknowledgement during external sampling.
Check initial page, exposed main window, modal and secondary teardown.
Sample after 250 ms and deferred deletion at cycles 0, 1, 5, 10, 25, 50,
75, 100, 150, 200 and 250. Sample again at one and five seconds idle.
Require clean exit. Extended runs add 375, 500, 750 and 1000.

A uses Fusion alone, B adds platform integration and C adds the style.
Rotate ABC, BCA, CAB per application and reverse each in pass two. Reject
whole rounds on failed interactions, invalid measurements, unexpected
plugins or incomplete shutdown. Keep failed attempts separate. Report
per-process interval changes and median pairwise slopes in KiB per 100
cycles before comparing matched cases. A private increase of 1024 KiB or
a slope of 256 after warm-up triggers investigation. Check ownership and
resource growth independently of byte cost.

Compare a justified candidate with the read-only original in six balanced
pairs per pass. Bootstrap paired savings separately per pass with 5000
draws and seed 20261224. Require elimination of confirmed defects, or an
80% slope reduction with positive lower confidence bound for progressive
growth, or 1024 KiB and 10% for excess bounded retention. Reject new idle
work, over 1024 KiB added unaffected retention, reproducible startup or
interaction regressions above 5%, or correctness failures.

## Diagnostic boundaries

The disposable Qt executable runs one scenario per process. The census
registers a destruction callback per observed identity, drops the entry at
destruction and aggregates by type and direct parent. It normalizes generated
QML suffixes across engine recreations. Root guards and the QML delegate
counters complement the census because the visual and QObject trees differ.
The process reports live identities, selected timers, glibc allocated bytes
and external procfs measurements. The final samples separate consumer
unload, explicit QML collection, engine destruction and allocator trimming.
The last two interventions are diagnostic controls only.

| Scenario | Boundary |
|---|---|
| L0–L1 | Empty app, surviving window, fresh Widgets and Quick windows |
| L2 | Reopen or recreate a popup, menu, dialog or command palette |
| L3 | Replace two Loader pages and unload, check the old weak guard |
| L4 | Recreate 100 standard buttons or shared icon buttons |
| L5 | Standard, shared and rich lists, 120 positions per traversal, fresh or pooled |
| L6 | Navigation in a copy of the demo, original model and 640 px buffer |
| L7 | Resource, theme, deferred and changing SVG inputs |
| L8 | Recreate engines singly and in pairs, destroy consumers immediately after requesting deferred icons |
| L9 | Refresh file and directory watches and replace a controlled observer |

B and C each run three processes per fixture, 250 cycles for most scenarios
and 100 for L5, L6 and L8. A separate scale matrix checks popup reuse,
rich delegates, Navigation, deferred icons and engine teardown on both
styles at 1, 1.25, 1.5 and 2. Only an exposed Wayland surface establishes
fractional scale. Offscreen runs are useful for debugging fixtures.

The installed owner census records descendant types by immediate parent,
registered timer intervals and Quick property binding bits. A binding bit
indicates a property with a binding. It does not count evaluations. L9
checks receivers and callback delivery for DocumentWatcher, including after
the receiving object dies. No application-wide connection count is inferred.
Inotify registrations are counted per descriptor. The fixture records the
configured document path. Kernel watch identifiers alone do not reveal
every resolved pathname.

Massif samples the installed Widgets process with the same workload and
separate snapshots at acknowledgements. Memcheck compares the empty,
Widgets window, Quick popup and async engine paths in A and C. GDB reads
the real resolver cache at checkpoints and the image provider at destruction.
The GDB process disables platform integration so the debugger cannot confuse
the platform and Core copies of the resolver.

## Installed baseline

Qt 6.12.1, 60 Hz, 150%, software rendering. Both passes completed all
54 processes and 13,500 application cycles without a rejected round.
Values below are median private KiB at each checkpoint over six fresh
processes per cell. The report retains each underlying trajectory. Median
paired deltas and slopes are computed within processes and rounds, so
subtracting columns of this table can produce different values.

| App | Case | 0 | 5 | 50 | 100 | 150 | 200 | 250 | Idle 5 s |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Widgets | A | 21966 | 13526 | 16332 | 18390 | 18430 | 18448 | 18466 | 18456 |
| Widgets | B | 30044 | 25554 | 31208 | 31032 | 33134 | 33386 | 33388 | 33388 |
| Widgets | C | 28200 | 23006 | 25646 | 28530 | 31364 | 33302 | 33322 | 33322 |
| Quick | A | 35384 | 36676 | 37066 | 37202 | 37290 | 37176 | 37202 | 37202 |
| Quick | B | 35394 | 36740 | 37008 | 37416 | 37094 | 37260 | 37284 | 37284 |
| Quick | C | 43332 | 43762 | 47090 | 47610 | 48270 | 48398 | 48050 | 48050 |
| Gallery | A | 64984 | 66900 | 68226 | 68226 | 68164 | 68228 | 68166 | 68166 |
| Gallery | B | 62902 | 64696 | 66138 | 66078 | 66074 | 65046 | 65050 | 65050 |
| Gallery | C | 70272 | 72332 | 73540 | 73540 | 73540 | 73518 | 73544 | 73544 |

**Gallery.** High confidence in one-time population. The first traversal
added 58 QQuickNumberAnimation and three QQuickColorAnimation descendants
of QQuickBehavior in C. All cases added one QQuickWindowAttached on
QQuickOverlay. Counts then held. Recreating the separate popup fixtures
left only their surviving engine. Reopening an existing popup kept its
subtree until owner destruction. No periodic cleanup is warranted.

**Widgets.** All cases added three QTextFrame objects owned by
QTextDocument and held that count. One A process went from 13,848 KiB
at 10 to 20,908 at 25 and back to 16,380 at 50. A C process went from
24,252 at 25 to 31,776 at 50 and back to 27,100 at 75. Spikes survive
in the raw records. Returning to the initial tab and draining deletes
cannot explain every byte of retained memory.

**Quick.** All processes checked destruction of the secondary window
on each cycle. No additional main-window descendants accumulated. The
earlier 15 MiB estimate did not recur as the median at 50 in this setup.
The original display and renderer can change that cost. Several early
versus late navigation CPU measurements and B window creation crossed
the 10% screen in both passes. Repeat both Quick and Widgets with their
controls to distinguish a continuing trend from warm-up and variation.

## Attribution

All 192 diagnostic processes completed. Only the six deliberate retention
controls showed repeated growth. They kept 250 live children each versus
one for bounded reuse. Both released everything at teardown. The separate
40 scale checks passed. The scope of that statement is the tracked census,
not the whole process heap.

- **Ownership and delivery.** Quick descendant property binding bits stayed
  at 2,294 in A/B and 2,771 in C through 50 cycles. Gallery decreased by one
  after first use, to 8,278 and 9,649 respectively. The occasional gallery
  timer was absent at both idle samples. Each surviving icon provider owned
  one 200 ms timer. Tracked providers and timers disappeared with the engines.
  The observer received exactly one controlled notification per registration
  and none after destruction. Repeated engine teardown, including immediately
  after deferred requests, left no tracked consumer or provider. The last
  control exercises the race without guaranteeing a worker was still busy.
- **Delegates.** Rich fresh traversal in C created 3,809 rows and destroyed
  3,800 by traversal 100. Pooled traversal created 11 and recorded 3,798
  reuses. No tracked subtree survived owner destruction. The Navigation
  buffer stayed at 640 px. The fixture forces layouts over the existing
  traversal range. It does not measure frame pacing.
- **Caches.** With 250 different SVG inputs, Core held 204 assets charged
  33,493,434 bytes against 33,554,432. Entry count plateaued by request 225.
  The process cache survived engine destruction. The provider held 28 images
  charged 16,515,072 bytes against 16,777,216 at its destructor. These are
  different lifetimes. Neither charge is a resident memory measurement.
- **Heap.** In A, Massif reported 9,476,223 live bytes at 50,
  11,459,319 at 200 and 11,459,303 at 250. C reported 140,513,388,
  148,244,956 and 148,277,068. The C initial snapshot already included
  128 MiB of allocated capacity for installed icon indexes. That capacity
  cannot explain a rising late slope. At cycle 200 the C image allocation
  tree included 6,709,248 bytes under QMessageBox and 3,794,688 under
  QPixmapIconEngine scaling. The plateau is consistent with image caching.
  This does not establish ownership of every transient private-memory spike.
- **Memcheck limitations.** Ten-cycle popup probes in A and C and deferred
  engine teardown in C each reported a single definite 64-byte loss in
  loader `resize_scopes` via `dlopen`. Both popup controls also reported
  a 16-byte invalid read in Qt's QStringView hashing during import resolution.
  Several runs reported conditional branches on uninitialized values, some
  without symbolic stacks. Empty controls were clean. These findings remain
  unresolved. They do not demonstrate a HoloNight per-cycle ownership failure.

Raw evidence is local under `build/perf/`. Baseline run
`lifecycle-baseline-20261228-010512-624686` and diagnostics run
`lifecycle-diagnostics-20261228-020645-075342` used the same staged
installation as the read-only original. Earlier attempts with an activation
timeout, rounded screen scale or missing loader symbols were excluded.
The benchmark code evolved during collection, including optional owner
counts and a single-read procfs breakdown. The installed binaries did not
change. Diagnostic and timing results remain separate.

## Extended validation and decision

Run `lifecycle-extended-20261228-022005-210402` repeated Quick and Widgets
in 36 fresh processes for 36,000 cycles. Both passes completed without a
rejected round. The first three columns below are medians of per-process
pairwise slopes between 250 and 1,000. The last three are medians of
within-round slope differences. All figures are KiB per 100 cycles.

| Application | Pass | A | B | C | B−A | C−B | C−A |
|---|---:|---:|---:|---:|---:|---:|---:|
| Widgets | 1 | 8.8 | 4.0 | 6.4 | −4.8 | 2.4 | −2.4 |
| Widgets | 2 | 4.3 | 6.7 | 2.1 | 5.1 | −6.7 | −2.7 |
| Quick | 1 | 10.4 | 51.7 | −31.7 | −17.2 | −50.7 | −67.9 |
| Quick | 2 | −6.4 | 3.2 | 62.1 | 5.2 | 58.9 | 68.5 |

Median full-integration private memory followed these trajectories.

| Application | 250 | 375 | 500 | 750 | 1,000 | Idle 5 s |
|---|---:|---:|---:|---:|---:|---:|
| Widgets | 33,412 | 33,418 | 33,436 | 33,454 | 33,454 | 33,454 |
| Quick | 48,228 | 48,280 | 48,476 | 48,382 | 47,970 | 47,970 |

In the shorter baseline, C−A slopes over 50–250 were +2,888 and
+3,955 KiB per 100 cycles for Widgets and +650 and +555 for Quick.
The extensions reject extrapolating these rates across a session. Gallery
C−A was zero in both baseline passes. The apparent gallery C−B difference
came from a drop in B. No repeated resource growth accompanied it.

**Interaction.** Quick C median CPU time entering Navigation rose from
2.39 to 3.27 ms and 2.86 to 3.17 ms between the first and last 50 cycles.
For Feedback the corresponding changes were 2.62 to 3.03 and 2.68 to
3.13 ms. At 201–250 Navigation was already at 3.48 and 3.15 ms.
Feedback elapsed medians stayed within 0.2 ms of their initial values.
No elapsed median or p95 exceeded the 10% screen in both extended passes.
The CPU changes merit tracking on future releases. They lack a matching
progressive object or resource increase.

**Isolated endpoints.** In the final round of pass two, Quick A gained
5,372 KiB private from 250 to 1,000, including only 120 KiB anonymous.
Widgets B gained 6,172 KiB private including just 64 KiB anonymous.
Both rose at the final checkpoint and held through idle. The evidence
does not establish an allocator leak. Preserve both observations and
repeat each affected round with private dirty pages grouped by mapping.

## Follow-up and closure

The mapping-level repeats were separate from the matched estimates.
In `p6-maps-20261228-035223`, Quick A grew by 92 KiB and Widgets B
by 28 KiB over 250–1,000. Neither earlier endpoint reproduced. Widgets C
in this repeat gained 2,124 KiB, including a 2,044 KiB jump in unnamed
private dirty mappings between 750 and 1,000. A second Widgets repeat
(`p6-maps-20261228-040820`) found 64 KiB growth in C with constant
10,240 KiB AnonHugePages. No mapping-level data exists for the original
outliers. Their causes remain inconclusive. The size alone cannot establish
a huge-page explanation. These nine additional processes add 9,000 cycles
without changing the primary sample.

**Close P6 with production unchanged.** Long runs show a plateau after
initial population. Tracked ownership, observer and cache evidence does
not support a HoloNight lifecycle defect. No candidate met the entry
criteria, so there was no candidate comparison or claimed saving. Preserve
the existing cache limits, monitoring, invalidation and delegate behavior.
Results apply to the headless software configuration. No hardware-dependent
finding required physical desktop access. Reopen if a repeated growth rate
or a reproducible ownership failure appears.

Verification included offline report regeneration, 143 benchmark tests,
132 native tests, the QML import policy, container acceptance, lifecycle
smoke and preflight, and the memory, recycling, Quick scrolling, idle,
icon and appearance smoke suites. The historical W2 and W8 Wayland checks
require a hardware renderer. Their offscreen smoke variants passed with
`--scale 1.5`. Native hardware W2 and W8 remain unverified.
