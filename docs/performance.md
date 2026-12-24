# Profiling HoloNight Qt on Linux

The [desktop performance roadmap](performance-roadmap.md) sets priorities
and records which investigations are complete or deferred.

Run from the component root with the normal development dependencies, Python 3,
Task and Linux procfs. See the [design](sdd/performance-audit/README.md) and
[first audit](performance-audit.md). Keep the machine quiet and power settings
constant. A desktop run opens many windows. Leave the tested monitor visible
and avoid moving the pointer, changing focus or resizing other windows.

```sh
task perf:build
task perf -- --smoke
task perf
task perf:idle -- --desktop
task perf:rendering -- --desktop
task perf:report -- RUN
task perf:compare -- BEFORE AFTER
```

`perf` builds, stages and runs the original audit groups sequentially. Individual tasks use
the last `perf:build` stage. Rebuild after source edits. No system install is
needed. Run IDs are the directory names printed under `build/perf/`. Each run
has metadata, JSON Lines samples and a Markdown report. Report and compare
default to the latest one or two sampled runs. Supply IDs explicitly when
switching workloads. Compare uses common metrics and rejects different display
modes, scale, refresh, backend and smoke settings. Check CPU, GPU and Qt
versions before interpreting changes. The comparison file goes in AFTER.

| Task | Workload and interpretation |
|---|---|
| `perf:startup` | 30 rotating rounds of 18 fresh processes. GUI and Widgets stop at construction and event processing. Quick and hybrid add a button window. Empty and gallery use automatic integration. |
| `perf:platform` | [Platform startup study](sdd/platform-startup/README.md). 30 rotating rounds of seven integration variants per executable. Requires `readelf`. Use `--trace` for separate file traces and `--desktop` for Wayland or XCB with a neutral desktop name. |
| `perf:platform-split` | [Deferred Quick Controls experiment](sdd/platform-split/README.md). 30 rotating rounds comparing production and split across GUI, Widgets, Quick, hybrid and late loading. Supports `--desktop`, `--trace` and `--smoke`. |
| `perf:platform-discovery` | [Engine-free discovery](sdd/platform-discovery/README.md). 30 balanced rounds comparing production and engine-free selection in two installation layouts. Requires `qmake6` and `readelf`. Supports `--desktop`, `--trace` and `--smoke`. |
| `perf:idle` | Five 30-second samples per window after five seconds settling. Empty, 100 shared frames with icons and the gallery landing page have no intended ongoing animation or focused editor. |
| `perf:controls` | Five fresh processes per case. Includes 100 and 1,000 buttons, 100 frames or icons, and 60 popup open/close pairs with transitions disabled. |
| `perf:rendering` | Five sequences per case. `buttonsFocus` traverses 100 buttons forward and back (199 focus assignments) under Fusion and Holonight. Compare initial and warm step and frame times, visual focus changes and object delta with the last button still focused. Other scenes take 120 steps. Scroll 24 logical pixels per step or request widths 800 through 918 in two-pixel increments twice. A tiling compositor can override requests. |
| `perf:surfaces` | Separate [surface study](sdd/surface-resize/README.md) with six fixed-window cases, each uniform and mixed. Runs geometry, pixel and signal checks before five rotating rounds. |
| `perf:memory` | Five processes per scene. Recreate engine, window and buttons or popup 25 times. Drain deferred deletes and compare cycle 25 with cycle 5. Inspect all cycles for a trend. |
| `perf:icons` | Time resolver phases without tracing, including sizes, DPR and additions. Separately verify cache and filesystem counts with strace. Compare 100 synchronous and deferred SVG buttons through an extra swap after loading. |
| `perf:appearance` | Compare unchanged reload with a dark-to-light and scale change. Check one reader, no duplicate file watches, effective signals and 100 palette bindings. File writes are outside the timer. |
| `perf:appearance-profile` | [Separate palette and shape costs](sdd/appearance-profile/README.md) across five fixtures on software and Wayland. Requires NumPy. Add `--profiles` for QML and native traces. |

`--smoke` shortens samples and repetitions for driver checks only. Default
rendering is offscreen software. `--desktop` uses Wayland or XCB. Backend 1
is software, 3 OpenGL and 5 Vulkan. Check the actual renderer with the timing
trace. Offscreen refresh is synthetic. `--trace` adds a separate strace pass
to startup, platform and idle, counting file operations until the result write, after
the idle marker where applicable. Inspect trace logs for repeated paths.
Unavailable tracing is recorded explicitly. Traces may include local paths.

## Everyday desktop workloads

The [two-pass desktop baseline](sdd/desktop-performance-baseline/README.md)
identified persistent memory across applications as the next priority.
Use the staged profile build, NumPy, a quiet hardware Wayland desktop and
a stable display. Hyprland mapping comparisons use `hyprctl`. Nested Sway
is required only when tiling prevents the resize preflight.

```sh
task perf:build
task perf:desktop -- --smoke
task perf:desktop -- --smoke --scale 1.25
task perf:desktop
task perf:desktop -- --scenario W7
task perf:desktop -- --report build/perf/desktop-<run-id>
```

The full run opens many windows and includes 18 one-minute concurrent idle
samples. Run checks separately. Keep the printed directory under `build/perf/`
for offline analysis. Smoke and fractional software checks establish coverage
only. Compare matched rounds within each pass. Both Quick reference programs
still load shared HoloNight controls. See the baseline for W1–W8 definitions,
instrumentation limits and how to interpret scheduler proxies.

## Reading results

* `none` uses Fusion without the HoloNight platform theme. `Fusion` adds the
  platform theme. `explicit` selects Holonight Quick Controls. `auto` lets the
  platform theme discover it. The last two use the platform's widget default.
  Compare within one executable. The gallery loads its real Main.qml from source
  without the executable's embedded QML cache or startup configuration.
* Times ending in `_us` are microseconds. Application timing begins immediately
  before construction, excluding exec and initial dynamic linking. Compilation
  includes imports. Creation includes initial bindings. First frame is cumulative
  through delivery of frameSwapped. Startup first/repeat distinguishes the
  first observation from subsequent fresh processes. OS caches are never flushed.
* `step_us` measures the synchronous call. `frame_us` covers that call through
  the next swap notification, including forced updates. First and warm separate
  the initial action from later steps. Neither measures physical display latency.
  p99 requires at least 100 observations. Investigate repeatable median increases
  above 10%. Frame budgets are 16.67, 8.33 and 6.94 ms at 60, 120 and 144 Hz.
* Standard buttons use identical QML under both styles. Grids extend below
  the viewport at 1,000 items. Rectangle omits semantic shape resolution,
  ToolButton omits semantic icon state handling and ItemDelegate omits the
  extra slots and layout of HnListDelegate. These are cost references.
  Width and resolved shape changes count selected binding outputs only.
* Idle thread tuples contain CPU milliseconds, scheduler timeslices and name
  for threads present at both endpoints. CPU percent uses one logical core.
  Timeslices approximate context switches. Dispatcher wakes include the
  measurement timer. Kernel wakeup attribution requires scheduler tracing.
  Shared memory accounting can vary with other processes. Object deltas count
  QObject descendants and can include lazy caches.
* The icon trace tables contain instrumented milliseconds. Use untraced
  `batch_ms` and request counts for timing. The original startup and icon
  scripts retain their existing command lines.

## Targeted diagnostics

Each command prints its own directory. Inspect diagnostic.log there. The
optional tools require local tracing permissions or a local debugger connection.

```sh
python3 benchmarks/trace.py perf buttons1000
perf report -i build/perf/RUN/perf.data
python3 benchmarks/trace.py callgrind button --kind gui --style auto
python3 benchmarks/trace.py callgrind button --kind gui --style explicit
callgrind_annotate --inclusive=yes build/perf/RUN/callgrind.out
python3 benchmarks/trace.py massif popup
ms_print build/perf/RUN/massif.out
python3 benchmarks/trace.py timing surface --desktop
python3 benchmarks/trace.py timing surfaceSharedPath --desktop
python3 benchmarks/trace.py perf surfaceProduction  # also saves symbols.txt
python3 benchmarks/trace.py overdraw surface --desktop
cmake --preset profile-qml
cmake --build --preset profile-qml --target profile_quick
python3 benchmarks/trace.py qml buttons100
python3 benchmarks/trace.py qml buttons100 --style Fusion
```

Open profile.qtd in Qt Creator's QML Profiler to examine bindings, creation
and JavaScript. Use the debug preset only in a trusted local session.
