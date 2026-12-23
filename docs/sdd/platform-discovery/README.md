# Engine-free Quick Controls discovery

## Question

Can automatic selection save at least 10% of Quick and hybrid application
construction while preserving style precedence and time to first frame?
The [startup study](../platform-startup/README.md) identified the temporary
engine as a candidate. The [split experiment](../platform-split/README.md)
also deferred library loading but exposed a configuration resource to clients.

This Linux benchmark keeps the installed implementation at `48bf4c0`.
Only `BUILD_BENCHMARKS` builds the experimental plugin. The driver stages
it in a sibling plugin root under `build/perf/prefix/lib/qt6` with the same
relative path to QML. There is no install rule, configuration registration,
environment mutation or import path cache in the plugin.

## Selection

The plugin mirrors the production argument checks, `QQuickStyle` and
`QQuickStylePrivate` default check and installation predicate. It finds the
loaded plugin with `dladdr` and requires readable adjacent plugins for
Holonight, Core, Controls and impl. For each module the first existing
`qmldir` must resolve to the canonical installed file.

Following [Qt import precedence](https://doc.qt.io/qt-6/qtqml-syntax-imports.html),
the resolver checks the executable directory, `qrc:/qt-project.org/imports`,
`qrc:/qt/qml`, legacy `QML2_IMPORT_PATH`, `QML_IMPORT_PATH` and the roots
from `QLibraryInfo::paths(QmlImportsPath)` in order. Plugin applications
omit the executable directory and both environment sources. Canonicalize
local paths and skip missing roots. Delegate relative, ambiguous, duplicate
or malformed entries to the original temporary engine inside the same plugin.

The probe reads the experimental decision through a benchmark-only exported
function after the last timestamp. Production labels follow the configured
case. In inspection processes the plugin checks its selection against a real
engine's import list before setting the style. The driver compares diagnostics,
Button and TextField source URLs, import lists, loaded modules and visible
Controls configuration against a fresh production process. Late probes pause
before loading the shared scene so the driver can inspect startup mappings.

## Reproduction

Run from the component root with the Wayland desktop visible. Use a matching
`qmake6` for the Qt installation paths. Keep profiler runs separate.

```sh
task perf:build
python3 -m unittest discover -s benchmarks
for pass in 1 2; do
  task perf:platform-discovery
  task perf:platform-discovery -- --desktop
done
task perf:platform-discovery -- --smoke --trace
for layout in environment default; do
  for variant in productionAuto enginefreeAuto; do
    for tool in loader perf callgrind; do
      python3 benchmarks/trace.py "$tool" "$layout" --kind quick --style "$variant"
    done
  done
done
```

Each pass uses 1,800 fresh processes with generic desktop identity. The
environment layout sets only the staged `QML_IMPORT_PATH`. The default layout
clears both overrides and copies the probes beside a private
[`qt.conf`](https://doc.qt.io/qt-6/qt-conf.html) listing the staged and
system QML roots. Within each layout the five applications, three selections
and two plugins occupy each position once in 30 rounds. Reversing alternate
rounds balances pair order and which layout runs first.

`samples.jsonl` records timings, selections, library paths, appearance watches
and live private memory and PSS. `dependencies.json` records ELF dependencies.
`report.md` separates the first observation from 29 repeats, with median,
nearest-rank p95, maximum and population standard deviation. Paired rows
subtract production from engine-free within each round. The initial observation
does not imply cold caches. Construction excludes executable loading.
Cumulative first frame runs from just before construction through the swap
signal. The late interval starts just before opening the scene library.

## Measurements

Qt 6.12.1 RelWithDebInfo, Intel Core i9-14900HX. The four runs below use
the same order throughout the tables. Software used offscreen rendering at
scale 1 and Wayland used OpenGL at scale 2. The baseline checkout was clean
before adding the benchmark. Metadata includes the uncommitted experiment.

| Pass | Directory under `build/perf/` | Reported refresh |
|---|---|---:|
| Software A | `20261223-141845-958275` | 60 Hz |
| Wayland A | `20261223-142017-269854` | 240 Hz |
| Software B | `20261223-142344-535884` | 60 Hz |
| Wayland B | `20261223-142540-454484` | 240 Hz |

For automatic Quick construction through the environment, the columns below
give **initial / repeat median / p95 / max / σ** in ms. Each run's report
includes these distributions for every probe, layout, style and paired
difference.

| Pass | Production | Engine-free |
|---|---:|---:|
| Software A | 2.98 / 3.17 / 7.58 / 7.68 / 1.35 | 1.64 / 1.79 / 2.60 / 2.74 / 0.34 |
| Wayland A | 5.31 / 6.60 / 12.17 / 12.86 / 2.61 | 3.70 / 5.47 / 8.61 / 9.11 / 1.96 |
| Software B | 2.92 / 4.08 / 7.46 / 7.65 / 1.83 | 2.56 / 1.85 / 4.47 / 4.51 / 1.11 |
| Wayland B | 8.16 / 5.16 / 7.45 / 10.07 / 1.16 | 4.55 / 3.96 / 5.14 / 5.38 / 0.52 |

Percentage changes compare repeat medians, with negative values indicating
less time. The first two columns of measurements use automatic selection.
The other two show construction under explicit overrides.

| Import source | Probe | Construction % | First frame % | Holonight % | Fusion % |
|---|---|---:|---:|---:|---:|
| environment | gui | -9.4 / -17.6 / -8.2 / -8.9 | — | -12.9 / +15.9 / +12.6 / +18.3 | +15.7 / +33.9 / +2.9 / +13.3 |
| environment | widgets | -16.6 / -28.5 / -20.3 / -19.6 | — | +6.8 / +33.7 / -6.5 / +4.8 | +4.0 / +3.2 / -0.3 / -5.7 |
| environment | quick | -43.4 / -17.2 / -54.5 / -23.3 | +6.7 / +3.5 / -2.9 / +1.9 | +4.2 / -17.8 / -8.6 / -11.8 | -4.2 / -17.9 / +24.2 / +6.3 |
| environment | hybrid | -41.6 / -17.0 / -43.7 / -25.5 | -3.2 / +3.4 / -13.7 / +0.9 | +5.4 / +13.5 / +10.9 / -2.0 | +3.2 / -1.1 / -0.4 / +11.1 |
| environment | late | -14.4 / -19.0 / -15.4 / -10.9 | +5.6 / -1.2 / -2.7 / -0.2 | +11.0 / +4.1 / +2.0 / +7.1 | -5.6 / +1.9 / -4.3 / -9.4 |
| default | gui | -22.7 / -30.4 / -10.6 / -14.6 | — | -11.5 / +13.2 / +13.0 / +3.1 | -1.1 / +17.3 / +5.9 / -8.2 |
| default | widgets | -4.6 / -12.2 / -18.5 / -10.0 | — | -2.2 / +21.7 / +13.7 / +14.5 | -1.9 / -5.7 / -5.3 / +7.7 |
| default | quick | -46.0 / -24.7 / -37.6 / -33.3 | -8.5 / +8.6 / -4.9 / -5.6 | +9.1 / +11.3 / +21.6 / +5.6 | +15.3 / +16.9 / +0.1 / +0.3 |
| default | hybrid | -38.0 / -15.4 / -49.5 / -20.3 | -0.1 / +4.1 / -3.8 / +4.0 | +4.2 / +2.1 / +19.4 / -6.0 | -0.1 / -2.7 / -8.9 / -5.2 |
| default | late | -12.6 / -8.1 / +2.5 / -23.7 | -2.1 / -2.7 / +0.3 / -5.7 | -13.3 / +26.8 / +9.7 / -16.3 | +1.5 / +9.4 / +5.9 / -6.2 |

Median paired differences in ms show how much work moved to the first real
engine. Medians of differences can differ from differences of medians.

| Import source | Probe | Construction | Engine | Cumulative first frame |
|---|---|---:|---:|---:|
| environment | quick | -1.30 / -1.49 / -1.98 / -1.26 | +0.45 / +0.75 / +0.63 / +0.53 | -0.05 / +0.78 / -1.55 / +0.35 |
| environment | hybrid | -1.32 / -1.47 / -1.74 / -1.40 | +0.42 / +0.61 / +0.51 / +0.50 | -1.14 / +1.28 / -2.47 / +0.39 |
| environment | late | -1.13 / -1.41 / -2.01 / -1.27 | +0.45 / +0.58 / +0.48 / +0.47 | +0.62 / -1.71 / +0.60 / -0.47 |
| default | quick | -1.43 / -1.74 / -1.35 / -1.85 | +0.42 / +0.81 / +0.76 / +0.47 | -1.12 / +0.99 / -2.72 / -1.70 |
| default | hybrid | -1.24 / -1.80 / -1.81 / -1.05 | +0.49 / +0.67 / +0.46 / +0.51 | -1.02 / -1.50 / -1.79 / +1.53 |
| default | late | -1.29 / -2.55 / -1.00 / -1.50 | +0.43 / +0.49 / +0.49 / +0.44 | -0.52 / -0.71 / +0.44 / -2.33 |

The engine phase grew by 0.42–0.81 ms. Automatic late library loading
changed by at most 15 µs in paired medians. No cumulative first-frame
regression above 10% repeated on either backend. The observed construction
savings therefore do not translate into a consistent first-frame gain.

### Compatibility and cost

All 35 inherited and 29 additional differential cases matched production
(`enginefree-tests-20261223-142820-730137`). Nine used explicit configuration,
51 used the resolver and four used the fallback for a relative path,
duplicate, empty component or file URL. Inspection matched the reference
engine in all 55 discovery cases. Tests exercised relocation, missing plugins,
both resource prefixes and competing environment roots for every module,
multiple installation roots, symlinks, nonexistent directories and plugin
applications. Application-owned Controls resources remained visible exactly
as in production. Registering Fusion after construction made the configuration
visible but left the already selected Holonight style in effect on late load.

All 1,200 experimental automatic samples avoided a temporary engine. The
two plugins had identical direct ELF dependency lists. Qt and QML module
paths matched in every timed pair. All 7,200 samples had one appearance
watch. Across selections and layouts paired median private memory ranged
from −480 to +56 KiB and PSS from −824 to +65 KiB. Automatic GUI and Widgets
used less memory. Small positive differences in Quick clients were within
tens of KiB. These snapshots measure live startup state only.

### Separate diagnostics

Software Quick with automatic selection produced the following whole-process
counts. File operations stop at publication. The strace set covers all 60
cases in `20261223-142902-161880`. The three other runs per row are listed
in `build/perf/discovery-traces.log` in loader, perf and Callgrind order.

| Layout | Plugin | File operations | Final relocations | perf samples | Callgrind instructions |
|---|---|---:|---:|---:|---:|
| Environment | Production | 1,678 | 36,339 | 79 | 542,187,626 |
| Environment | Engine-free | 1,703 | 36,354 | 110 | 536,831,921 |
| Default | Production | 1,695 | 36,339 | 139 | 542,122,946 |
| Default | Engine-free | 1,717 | 36,353 | 140 | 536,657,902 |

Callgrind suggests roughly 1% fewer instructions over the whole process.
The short perf recordings are too sparse to attribute small changes to a
specific function. The experiment adds a plugin search directory ahead of
production. The driver also resolves the decision function after timing but
before publication. Both affect file counts. Explicit GUI recorded 512
operations versus 469 in the environment layout, and explicit Holonight
Widgets recorded 555 versus 511 in the default layout.

## Decision

**Keep production discovery unchanged.** Automatic Quick and hybrid
construction improved by 37.6–54.5% on software and 15.4–33.3% on Wayland.
Selection, configuration visibility, dependency loading and first-frame
checks passed. Three explicit overrides exceeded the 10% construction
regression limit in both Wayland runs.

| Layout and probe | Override | Median change A / B | Paired median A / B |
|---|---|---:|---:|
| Environment GUI | Holonight | +15.9% / +18.3% | +1.130 / +0.155 ms |
| Environment GUI | Fusion | +33.9% / +13.3% | +0.361 / +0.265 ms |
| Default Widgets | Holonight | +21.7% / +14.5% | +0.068 / +0.252 ms |

Explicit selection bypasses the resolver. These results fail the acceptance
rule but cannot establish that the path algorithm caused the regressions.
Timing varied substantially during Wayland A, and some benchmark tests ran
during the first passes. The paired differences are considerably smaller
than the changes in independent medians suggest. A follow-up should match
plugin search roots and repeat on an idle desktop before reconsidering
production adoption.

The [matched-layout follow-up](../platform-discovery-matched/README.md)
repeats these cases with a second production copy as a noise control.
