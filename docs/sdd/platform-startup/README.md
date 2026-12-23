# Platform theme startup and Quick Controls discovery

## Question and scope

Which part of [platform startup](../../performance-audit.md) could save at
least 10% of median application construction in two independent passes?
Measure through the first button frame too, since initialization may move
to the application's own engine. This experiment leaves the installed plugin,
API and style selection unchanged.

See the [deferred Quick Controls experiment](../platform-split/README.md)
for the subsequent prototype and late-load compatibility results.
The [engine-free study](../platform-discovery/README.md) measures the cost
of discovery while retaining the production dependencies.

## Reproduction

Run from the component root on an otherwise quiet machine with stable power
settings. Leave the desktop visible. Use the [profiling guide](../../performance.md)
for prerequisites and interpretation.

```sh
task perf:build
task perf:startup -- --trace
task perf:platform -- --trace
task perf:platform
task perf:platform -- --desktop
task perf:platform -- --desktop
python3 benchmarks/test_report.py
```

Each platform pass rotates 28 cases across 30 rounds. Every observation uses
a fresh process. GUI and Widgets process events after construction. Quick and
hybrid also load the same button and wait for the first swap. The benchmark
sets `XDG_CURRENT_DESKTOP=generic` for all desktop variants because a HoloNight
desktop name can implicitly select the plugin even with an empty theme variable.

| Case | Platform theme | Quick Controls |
|---|---|---|
| none | No HoloNight integration | Fusion |
| core | Shared theme implementation and icon resource | Fusion |
| linked | Core with production dependencies retained by the linker | Fusion |
| engine | Linked plus a temporary `QQmlEngine().importPathList()` | Fusion |
| productionFusion | Installed production | Fusion |
| productionExplicit | Installed production | Holonight |
| productionAuto | Installed production | Automatic Holonight |

Fusion cases also force the Fusion widget style. The last two allow the
platform widget default. Compare like styles. The three experimental plugins
live under `build/profile/benchmarks/VARIANT/lib/qt6/plugins/platformthemes`.
Only benchmark builds create them. Their search root precedes the staged
production root, which also supplies the runtime libraries and QML modules.
This extra root can affect comparisons across plugin layouts.

The driver saves ELF dependencies in `dependencies.json`, checks mapped
libraries and the exact theme path per process, and verifies widget plugin
and Quick style selection where applicable. See `samples.jsonl` for mappings,
watches and memory. In `report.md`, paired rows subtract the right case from
the left within each round before computing statistics. `initial_process_`
is the first observation, with no cache flush. `repeat_` covers the other
29 processes. Reports include medians, nearest-rank p95, maximum and population
standard deviation. Construction starts after executable loading. First frame
is cumulative from the same start through the swap notification.

Run diagnostics separately from timings. Each invocation prints its output
directory. Inspect `diagnostic.log` for glibc loader statistics, `symbols.txt`
for native samples and `callgrind.out` with `callgrind_annotate --inclusive=yes`.

```sh
for kind in gui quick; do
  for style in core linked engine productionExplicit productionAuto; do
    for tool in loader perf callgrind; do
      python3 benchmarks/trace.py "$tool" button --kind "$kind" --style "$style"
    done
  done
done
```

## Measurements

Baseline `8ef211a` plus benchmark changes, Qt 6.12.1 RelWithDebInfo, Intel
Core i9-14900HX, powersave governor. No concurrent builds. Each cell gives
pass A / B in milliseconds for the 29 repeat processes. All times are medians
unless indicated. Negative differences are possible. A median of differences
can even have the opposite sign to a difference of medians, especially in
the noisy software GUI runs.

The first table for each backend gives application construction. The second
gives paired differences. Fusion, explicit and auto denote production cases.
Core includes theme construction, remaining dependencies and plugin lookup.
Linked adds dependency loading. Engine adds import path retrieval and engine
construction and destruction. Fusion minus linked estimates selection checks
with different search layouts. Auto minus explicit includes all discovery.

### Offscreen software

| Probe | None | Core | Linked | Engine | Fusion | Explicit | Auto |
|---|---:|---:|---:|---:|---:|---:|---:|
| GUI | 0.74 / 0.94 | 1.83 / 2.11 | 7.47 / 9.86 | 9.40 / 10.18 | 8.34 / 7.61 | 8.22 / 9.08 | 7.95 / 10.46 |
| Widgets | 0.72 / 0.86 | 1.87 / 2.26 | 8.53 / 8.57 | 9.57 / 8.98 | 7.12 / 7.08 | 7.52 / 8.06 | 8.53 / 9.38 |
| Quick | 0.70 / 0.86 | 1.58 / 1.58 | 1.67 / 1.66 | 3.01 / 2.89 | 1.68 / 1.62 | 1.66 / 1.59 | 3.02 / 3.13 |
| Hybrid | 0.80 / 0.78 | 1.66 / 1.63 | 1.71 / 1.71 | 3.02 / 3.10 | 1.64 / 1.71 | 2.01 / 1.96 | 3.22 / 3.24 |

| Probe | Core − none | Linked − core | Engine − linked | Fusion − linked | Auto − explicit |
|---|---:|---:|---:|---:|---:|
| GUI | 1.05 / 1.17 | 5.61 / 7.43 | 1.17 / 0.81 | -0.23 / -1.28 | 1.16 / 1.31 |
| Widgets | 0.91 / 1.19 | 6.12 / 6.49 | 1.03 / 1.30 | -0.14 / -0.81 | 1.29 / 1.46 |
| Quick | 0.88 / 0.84 | 0.12 / 0.06 | 1.32 / 1.21 | -0.01 / -0.06 | 1.36 / 1.43 |
| Hybrid | 0.87 / 0.88 | 0.04 / 0.14 | 1.22 / 1.40 | -0.10 / 0.10 | 1.23 / 1.32 |

### Wayland OpenGL, scale 2, 240 Hz

| Probe | None | Core | Linked | Engine | Fusion | Explicit | Auto |
|---|---:|---:|---:|---:|---:|---:|---:|
| GUI | 2.72 / 2.46 | 3.56 / 3.23 | 8.59 / 8.31 | 9.99 / 9.65 | 8.72 / 8.25 | 8.51 / 8.40 | 9.84 / 9.83 |
| Widgets | 2.43 / 2.50 | 3.27 / 3.25 | 8.91 / 8.46 | 9.77 / 9.55 | 8.43 / 8.36 | 8.77 / 8.56 | 10.52 / 10.01 |
| Quick | 2.47 / 2.52 | 3.52 / 3.45 | 3.58 / 3.65 | 4.95 / 4.99 | 3.59 / 3.59 | 3.55 / 3.58 | 5.07 / 5.10 |
| Hybrid | 2.69 / 2.75 | 3.62 / 3.53 | 3.75 / 3.67 | 5.12 / 5.00 | 3.79 / 3.62 | 4.03 / 4.04 | 5.39 / 5.55 |

| Probe | Core − none | Linked − core | Engine − linked | Fusion − linked | Auto − explicit |
|---|---:|---:|---:|---:|---:|
| GUI | 0.78 / 0.77 | 5.27 / 5.09 | 1.32 / 1.25 | 0.05 / -0.04 | 1.44 / 1.55 |
| Widgets | 0.81 / 0.74 | 5.42 / 5.36 | 1.16 / 1.09 | -0.42 / -0.15 | 1.40 / 1.39 |
| Quick | 0.99 / 0.97 | 0.07 / 0.07 | 1.53 / 1.23 | -0.04 / -0.01 | 1.46 / 1.62 |
| Hybrid | 0.93 / 0.78 | 0.11 / 0.20 | 1.51 / 1.31 | 0.10 / -0.01 | 1.30 / 1.50 |

### Variation in the largest paired costs

GUI and Widgets use linked minus core. Quick and hybrid use automatic minus
explicit. All values are milliseconds, A / B.

| Backend | Probe | Median | p95 | Maximum | σ |
|---|---|---:|---:|---:|---:|
| Software | GUI | 5.61 / 7.43 | 12.01 / 12.60 | 12.37 / 13.42 | 2.50 / 2.45 |
| Software | Widgets | 6.12 / 6.49 | 10.07 / 10.91 | 10.91 / 13.09 | 2.22 / 2.18 |
| Software | Quick | 1.36 / 1.43 | 3.14 / 3.19 | 3.47 / 3.79 | 0.77 / 0.75 |
| Software | Hybrid | 1.23 / 1.32 | 1.92 / 4.13 | 2.23 / 4.76 | 0.54 / 1.13 |
| Desktop | GUI | 5.27 / 5.09 | 15.84 / 5.65 | 23.90 / 6.44 | 4.55 / 0.51 |
| Desktop | Widgets | 5.42 / 5.36 | 9.88 / 6.11 | 11.13 / 6.40 | 1.61 / 0.50 |
| Desktop | Quick | 1.46 / 1.62 | 2.99 / 2.22 | 5.53 / 2.35 | 1.10 / 0.50 |
| Desktop | Hybrid | 1.30 / 1.50 | 2.33 / 2.66 | 3.67 / 2.92 | 0.77 / 0.50 |

### First-frame cross-check

| Backend and probe | Explicit | Auto | Paired auto − explicit | Paired engine − linked |
|---|---:|---:|---:|---:|
| Software Quick | 42.97 / 41.58 | 43.11 / 42.66 | 0.12 / −0.01 | 0.94 / −0.10 |
| Software hybrid | 42.72 / 44.15 | 40.91 / 42.49 | −0.15 / 0.14 | 0.45 / 1.48 |
| Desktop Quick | 84.21 / 82.17 | 79.29 / 78.40 | −4.13 / −4.58 | 1.43 / 1.52 |
| Desktop hybrid | 84.43 / 83.22 | 79.37 / 79.03 | −5.21 / −4.31 | 2.25 / 1.82 |

The automatic path starts slower but reaches the desktop swap earlier in both
passes. Quick compilation including imports took 16.33 / 14.97 ms automatic
versus 20.72 / 20.83 ms explicit. The application's own engine took about
0.66 versus 1.12 ms. The Fusion engine experiment alone increased desktop
time to swap. These comparisons cannot establish why compilation differs.
Case rotation changes the starting point but generally preserves neighbor
order. Shared caches, scheduling and style initialization may all matter.
Software paired swap differences changed sign across passes.

## Attribution

* ELF inspection found matching direct dependencies for linked, engine and
  production. GUI, Widgets and core had no direct Quick or QML dependencies.
  Offscreen GUI mapped 3 Qt libraries without integration, 4 with core and
  13 with linked. Wayland added one in every case. Quick and hybrid pay much
  of that cost before the application timer starts.
* In software GUI, linked added 1,492 / 1,504 KiB private and 4,569 / 4,584 KiB
  PSS over core. Engine added 488 / 476 KiB private over linked. Automatic
  added 472 / 492 KiB over explicit. Quick showed little additional private
  memory after swapping. Every integrated process had one appearance file
  watch and baselines had zero.
* GUI loader statistics started at 10,910 relocations in both core and
  linked, ending at 12,928 and 27,258 respectively. Callgrind counted
  18.53 versus 56.42 million inclusive instructions in `_dl_relocate_object`
  and 3.87 versus 43.72 million in `dl_open_worker`. These overlap. The
  plugin factory itself stayed near 0.95 million in both. The linked GUI
  file trace opens Quick Controls, Quick and Quick Templates. The native
  profile samples both the dynamic linker and font initialization.
* GUI file operations to publication rose from 398 (core) to 514 (linked)
  and 545 (engine). Production explicit took 469 and automatic took 642,
  matching the original startup workload. Automatic included 16 operations
  naming `qmldir` across the four modules, including application-local misses,
  staged hits and path canonicalization. Each integrated GUI trace opened
  the appearance file once. Quick explicit and automatic took 1,536 and
  1,682 operations. Counts alone give no elapsed cost.
* GUI Callgrind put 7.97 million inclusive instructions in automatic
  `selectQuickControlsStyle` versus 57 thousand explicit. Of the automatic
  count, 6.74 million were in engine construction and about 274 thousand in
  `resolvesToInstallation`. The experimental factory grew from 0.95 million
  linked to 8.54 million with the temporary engine. That closely tracks the
  production factory increase from 1.00 to 8.91 million.
* Quick started with 25,702 relocations and ended at 29,070 for both
  core and linked. Their inclusive relocation costs were 56.30 and 56.33
  million instructions. The production Quick selector took 7.95 million
  automatic versus 53 thousand explicit. Across the whole process, engine
  construction rose from 6.74 to 11.43 million instructions, consistent
  with some initialization being shared between engine instances.
* Native profiles cover the process including executable loading, font setup
  and teardown. They are sparse, with some unresolved system symbols. Quick
  samples also include QML thread and rendering work. Instrumented runs and
  loader statistics are supporting evidence only. Some diagnostics overlapped
  acceptance work after the timed passes.

## Decision

1. **Investigate separating Quick integration from the core plugin first.**
   On desktop, linked minus core is 5.09–5.42 ms for GUI and Widgets, about
   51–54% of automatic construction. Both software passes also clear the 10%
   threshold. The matching dependencies, relocation counts and factory costs
   make this the strongest opportunity. This is an estimate of removable
   work. A real integration split has its own cost and must still handle
   applications loading Quick later.
2. **Investigate engine-free discovery second.** Desktop automatic selection
   added 24–32% of automatic construction for Quick and hybrid, with an even
   larger share on software. Engine-only measurements explain most of it.
   Require a first-frame comparison before adopting any change. Explicit
   selection did not reliably improve time to swap.
3. **Defer module-check and appearance changes.** Module validation is small
   in the instruction profiles. The core difference also includes dependency
   loading, so it cannot isolate palette or configuration work. The Fusion
   comparison gives no consistent positive cost for explicit checks.

A production design must preserve automatic style selection, environment,
command-line, configuration and application overrides, import precedence,
relocation, missing or incomplete installations and shadowed modules.
Validate with the isolated package tests and rerun both benchmarks. No
production optimization is part of this study.

## Local evidence

Under `build/perf/` with date prefix `20261222-`, software A/B are
`133503-172241` and `133538-365249`, desktop A/B are `141136-778390` and
`141236-384926`. The sandbox blocked the separate trace after software A.
The unrestricted startup reference is `141332-261383`. The unrestricted
platform trace and additional software pass are `141403-308623`. That pass
gave 4.98 / 5.13 ms for GUI / Widgets linked minus core and 1.31 / 1.25 ms
for Quick / hybrid automatic minus explicit. Its paired automatic swap
differences were −4.50 / −4.51 ms. Keep it separate because the sandbox
environment differed. See `platform-diagnostics.log` for the run directory
of each loader, perf and Callgrind invocation.
