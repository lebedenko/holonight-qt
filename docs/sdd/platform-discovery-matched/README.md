# Engine-free discovery with matched plugin layouts

The [original study](../platform-discovery/README.md) found slower Wayland
construction in three explicit-style cases that bypass discovery. The trial
also searched an extra plugin directory and had a different ELF runtime path.
This experiment asks whether those regressions recur with both differences
removed and how often identical production binaries disagree.

## Reproduction

Use an idle Wayland desktop and the Qt installation selected by `qmake6`.
Run these commands from the component root, with no concurrent builds,
profilers or tests.

```sh
task perf:build
python3 -m unittest discover -s benchmarks
task perf:platform-discovery-matched -- --study
task perf:platform-discovery-matched -- --diagnostics
```

The task alone runs one offscreen pass. Add `--desktop` for Wayland or
`--smoke` for one round. Each invocation creates a timestamped directory
under `build/perf`. The study runs two sequential passes per backend.
If a control crosses the limit in the same direction twice, retain those
passes as inconclusive for that comparison and run the whole backend twice
more. A second unstable control rules out a production recommendation.

## Controls and measurements

Production starts from clean revision `4d7c1ef`. The benchmark adds a
separate CMake target for the existing experimental source, inheriting the
production installation RUNPATH. No installation rule changes. Each process
receives one plugin search root under `prefix/lib/qt6`. Both `prodA` and
`prodB` copy the installed theme. The `trial` root contains the experiment.
All three include the same Widgets style. Before each pass the driver checks
inventories, hashes, direct dependencies and `$ORIGIN/../../../`. All
variants share system Qt and staged QML. The environment configuration sets
`QML_IMPORT_PATH`. The default configuration uses a private `qt.conf`
beside copies of the five probes and clears both QML path overrides.

Each round rotates the 30 application, selection and layout combinations.
Each combination occupies every position once in 30 rounds. The three
variants run consecutively in each of six orders five times. Each probe
publishes timings and pauses for live mapping, memory and appearance checks.
Only then does the driver request the experimental decision. Separate
compatibility processes compare discovery with a real engine.

Each pass stores raw rows in `samples.jsonl`, build and display information
in `metadata.json` and `system.json`, and staging evidence in `plugins.json`
and `dependencies.json`. In `report.md` the initial observation is separate
from the 29 repeats. It need not represent a cold cache. Paired differences
subtract within each round before summarizing. Thresholds use the percentage
change between independent repeat medians in `changes.json`.

For each backend and layout require at least 10% faster automatic Quick
and hybrid construction against both copies in both passes. Reject repeated
slowdowns above 10% for all GUI, Widgets and explicit construction cases
or any cumulative first frame, including late loading. Apply the same
repeatability test in both directions to B versus A for all construction
and cumulative frame measurements. Check memory and watches separately.

## Results on 23 December 2026

**Keep production unchanged.** The automatic gains held, but explicit
Fusion construction failed the regression criterion. The Wayland control
also remained unstable on the one permitted repeat. The data do not support
starting a production implementation milestone.

Evidence is under `build/perf/matched-20261223-150619-130469`. The original
four passes used 10,800 fresh processes and the Wayland repeat added 5,400.
Each pass has 2,700 rows. The machine used an Intel Core i9-14900HX,
Qt 6.12.1 and RelWithDebInfo (`-O2 -g -DNDEBUG`). The offscreen software
backend reported 60 Hz and scale 1. Wayland used graphics API 3 on a
2560 × 1600 display at 240 Hz with compositor scale 1.25 and probe device
pixel ratio 2. One-minute load averages ranged from 0.71 to 1.87 offscreen,
1.45 to 2.52 on the original Wayland runs and 2.28 to 2.93 on the repeat.
No builds, tests or profiling ran in the measurement window. These are
desktop observations with no CPU isolation.

### Automatic construction

Each cell gives the percentage reduction in median construction time
against A / B. The two right columns use the private default configuration.

| Backend and pass | Environment Quick | Environment hybrid | Default Quick | Default hybrid |
|---|---:|---:|---:|---:|
| Offscreen 1 | 42.3 / 52.6 | 40.6 / 39.4 | 42.8 / 46.9 | 46.8 / 37.7 |
| Offscreen 2 | 48.6 / 38.7 | 38.1 / 39.0 | 38.8 / 33.9 | 34.8 / 34.3 |
| Wayland 1 | 35.1 / 25.8 | 30.1 / 24.2 | 33.7 / 29.4 | 27.1 / 24.4 |
| Wayland 2 | 24.0 / 24.2 | 24.6 / 23.7 | 22.9 / 28.0 | 24.6 / 22.5 |
| Wayland repeat 1 | 32.3 / 34.6 | 22.5 / 28.6 | 23.4 / 27.5 | 19.7 / 26.4 |
| Wayland repeat 2 | 31.5 / 33.6 | 14.7 / 22.7 | 23.3 / 30.5 | 25.8 / 22.5 |

No cumulative first-frame regression above 10% repeated against either
production copy on either backend. One offscreen pass reached +14.0%
against B in the default layout. The next pass peaked at +7.4% there.

### Control variability and explicit selection

Offscreen B versus A construction differences ranged from −22.4% to
+23.0% across individual cases. None crossed the threshold twice in the
same direction. On Wayland the default automatic late probe took +10.7%
and +25.1% longer with B. That comparison is inconclusive. The fresh passes
gave −21.5% and +1.8% there, but environment GUI Fusion then measured
−16.5% and −11.6% for B versus A. That repeat comparison is also
inconclusive. Neither pair had a repeatable first-frame control failure.

The earlier Wayland regressions for environment GUI Holonight and default
Widgets Holonight did not recur twice in either pair. Environment GUI Fusion
changed by +16.4% and −18.7% against A in the original pair and +14.0%
and −1.2% against B. Its repeat failed the control check above.

The following **construction slowdowns** did repeat in the environment
layout. Each row compares independent medians in two consecutive passes.

| Backend | Fusion probe | Reference | Pass 1 | Pass 2 |
|---|---|---|---:|---:|
| Offscreen | Late | A | +16.8% | +24.2% |
| Offscreen | Late | B | +17.8% | +39.0% |
| Offscreen | Widgets | B | +16.9% | +16.1% |
| Wayland repeat | Late | B | +19.7% | +13.1% |

Explicit styles bypass the resolver. The timing failures are real under
the acceptance rule, but they do not identify a cause.

### Compatibility and live memory

All 64 differential scenarios matched production. All 1,800 timed
automatic trial processes reported engine-free selection across the two
layouts. Direct dependencies matched and all 5,400 triples mapped the same
Qt libraries. Every timed process had one appearance watch. Across cases
and passes the paired median trial differences against either copy ranged
from −516 to +56 KiB private and −851 to +70 KiB PSS. The largest reductions
were in automatic GUI and Widgets. The small positive differences give
no evidence of substantial retained growth. These are live snapshots at
publication and cannot establish long-term memory behavior.

### Separate diagnostics

Offscreen evidence is in `build/perf/matched-20261223-152722-883954`.
Entries are ordered A / B / trial. Scans count nonempty directory reads
under the staged plugin root. File operations exclude those reads and
stop at the first JSON write. Loader, perf and Callgrind cover separate
whole processes including teardown, without requesting the decision.

| Layout and selection | Scans | File operations | Final relocations | perf samples | Callgrind instructions (millions) |
|---|---|---|---|---|---|
| Environment Quick auto | 1 / 1 / 1 | 1679 / 1679 / 1664 | 36339 / 36339 / 36351 | 93 / 78 / 82 | 542.04 / 542.05 / 536.59 |
| Default Quick auto | 1 / 1 / 1 | 1699 / 1699 / 1680 | 36339 / 36339 / 36350 | 81 / 108 / 100 | 541.90 / 542.04 / 536.51 |
| Environment GUI Holonight | 1 / 1 / 1 | 470 / 470 / 470 | 27255 / 27255 / 27255 | 33 / 26 / 28 | 145.33 / 145.59 / 145.42 |
| Environment GUI Fusion | 1 / 1 / 1 | 470 / 470 / 470 | 27255 / 27255 / 27255 | 28 / 32 / 40 | 145.49 / 145.44 / 145.62 |
| Default Widgets Holonight | 2 / 2 / 2 | 513 / 513 / 513 | 30059 / 30059 / 30059 | 55 / 45 / 51 | 151.31 / 151.17 / 151.11 |

The extra explicit file operations observed in the earlier study disappeared
with matched layouts and deferred decision lookup. Automatic Quick saved
15 or 19 file operations and about 1% of instructions, with 12 or 11 more
relocations respectively. The short perf recordings cannot reliably attribute
small differences to individual functions.

The [CPU affinity study](../platform-discovery-affinity/README.md) reanalyzes
these six passes and tests scheduling on the most variable cases.
