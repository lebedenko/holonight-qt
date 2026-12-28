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
