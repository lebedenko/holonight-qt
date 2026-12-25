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
motivated the [P3 memory investigation](sdd/memory-footprint/README.md).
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

## Installed application startup

[P1](sdd/application-startup/README.md) found a 49 ms cold style difference
in the installed Quick demo. The split platform plugin improved warm Widgets
medians but failed the second confidence interval and changed late Quick
style selection. Production remains unchanged. Investigate icon palette
construction in [P2](performance-roadmap.md#p2--control-and-icon-creation).

Run the installed Widgets demo, Quick demo and controls gallery through
`perf:application-startup`. The synthetic `perf:startup` task is unchanged.
Use NumPy and a quiet Labwc Wayland session with one 125% output at 59.997 Hz,
the GTX 1660 SUPER, `wlr-randr` and `nvidia-smi`. Leave the desktop visible.
Run each command separately and keep builds, tests and traces outside timing.
Allow several minutes and hundreds of windows for a full run.

```sh
task perf:build
python3 -m unittest discover -s benchmarks
task perf:application-startup -- --smoke --scale 1.25
task perf:application-startup -- --smoke
task perf:application-startup -- --diagnostics
task perf:application-startup -- --callgrind quick
task perf:application-startup
task perf:application-startup -- --report build/perf/startup-<run-id>
```

Only the native full run supplies timing evidence. Diagnostics use strace,
readelf and ldd. Inspect `preflight/reference/<case>/<app>/` for the file trace,
private cache paths, dependency list, loader and QML logs and monotonic probe
markers. Callgrind uses offscreen software for one application across A/B/C.
Use `cpu/<case>/inclusive.txt` to locate work, never to estimate Wayland latency.

Keep the printed directory for offline replay. Inspect `metadata.json` and
`samples.jsonl` before interpreting `report.json`. Each pass/application/cache
group reports distributions and paired differences. Positive latency differences
mean slower launches. The interval is in the metric's original units and
`paired_pct` is the median of round percentages. Discard an entire failed run
and retain its directory. External window mapping is unavailable on Labwc.

For same-build noise install the unchanged build twice in fresh directories.
Keep the original untouched. Repeat the comparison with a new candidate
prefix after rebuilding with the same compiler, settings and dependencies.
Supply `--changed lib/relative/path.so` once per reviewed library difference.
The comparison measures C, with the same probes and identical executables.

```sh
cmake --install build/profile --prefix "$PWD/build/perf/p1-original"
cmake --install build/profile --prefix "$PWD/build/perf/p1-repeat"
task perf:application-startup -- --baseline build/perf/p1-original --candidate build/perf/p1-repeat
```

To reproduce the Widgets diagnostic, copy the original into a fresh prefix
with only the platform plugin replaced by the benchmark split plugin. This
layout handles the explicit Widgets case only. Never install it for normal use.

```sh
python3 - <<'PYTHON'
from pathlib import Path
import shutil

root = Path("build/perf")
target = root / "p1-split"
shutil.copytree(root / "p1-original", target, ignore=shutil.ignore_patterns("libqholonight.so"))
shutil.copy2(root / "prefix/lib/qt6/split/platformthemes/libqholonight.so",
             target / "lib/qt6/plugins/platformthemes")
PYTHON
task perf:application-startup -- --baseline build/perf/p1-original --candidate build/perf/p1-split \
  --widgets-only --changed lib/qt6/plugins/platformthemes/libqholonight.so
```

For the full split comparison, keep both plugins available so Quick can
delegate. The runner checks both plugin origins for Quick and only the split
platform plugin for Widgets. The final test reproduces the late-load style
difference documented in the [P1 decision](sdd/application-startup/README.md).

```sh
python3 - <<'PYTHON'
from pathlib import Path
import shutil

root = Path("build/perf")
for name in ("p1-control", "p1-trial"):
    shutil.copytree(root / "p1-original", root / name)
    shutil.copytree(root / "prefix/lib/qt6/split", root / name / "lib/qt6/split")
PYTHON
task perf:application-startup -- --baseline build/perf/p1-control --candidate build/perf/p1-trial --split-candidate
python3 benchmarks/test_split.py SplitTests.test_restore_style_before_late_load
```

## Desktop memory footprint

[P3](sdd/memory-footprint/README.md) found that bounded SVG reads retained
excess buffer capacity. Compacting cached SVGs saved 6.66 and 9.41 MiB
private and 6.68 and 10.03 MiB PSS across the three installed applications.
The size of the effect depends on page allocation and the assets in use.

Use a quiet native Hyprland session with `hyprctl`, accessible Linux
procfs, hardware Quick rendering and the same focused monitor throughout.
Run one window workload at a time. Diagnostics require Valgrind Massif,
`vgdb` and GDB with Python and local debug symbols. The debugger reads
Qt private fields and present bits for benchmark-owned asset buffers.
Verify these expressions when changing Qt or the probes.

```sh
task perf:build
task perf:footprint -- --smoke
task perf:footprint -- --smoke --scale 1.25
task perf:footprint -- --diagnostics
# Finish builds, checks and diagnostics before starting the quiet run.
task perf:footprint
task perf:footprint -- --report build/perf/footprint-<run-id>
```

The full attribution schedule takes roughly 86 minutes. For each of A, B
and C it measures the three applications concurrently and in
isolation, at settlement and after 60 seconds idle. Fractional smoke uses
offscreen software. Diagnostics store stage samples and W8 checkpoints in
`diagnostics/results.jsonl` and `diagnostics/retention.jsonl`, with debugger
logs and detailed Massif snapshots in subdirectories. Keep the complete
run directory for each collection. Offline replay reads the original
metadata, SHA-256 inventory, schedule, samples and mappings. JSON contains
distributions, mapping categories and reconciliation flags. Markdown
summarizes paired private clean, private dirty, PSS and anonymous changes.

For a production comparison, install the unchanged profile into a fresh
baseline prefix before editing. Use identical build settings and a second
fresh prefix after rebuilding the candidate. The following example names
the two libraries affected by the SVG change. Review the actual differences
and repeat `--changed` once per expected library. Application hashes must
match. Pass the installation roots containing `bin/` and `lib/`.

```sh
cmake --install build/profile --prefix "$PWD/build/perf/p3-baseline"
# Apply and build the candidate, then install into the second prefix.
task perf:build
cmake --install build/profile --prefix "$PWD/build/perf/p3-candidate"
task perf:footprint -- --baseline build/perf/p3-baseline --candidate build/perf/p3-candidate \
  --changed lib/qt6/plugins/platformthemes/libqholonight.so \
  --changed lib/qt6/qml/Holonight/Core/libholonight_core_qml.so
```

Allow over three hours for a full comparison. It checks A and B selection,
runs matched C interactions and measures eight pairs per scope and pass
after warm-up. Positive baseline minus candidate memory values are savings.
Review the memory and idle gate alongside `interactions.jsonl`, the report's
interaction flags, individual action distributions, retention trajectories
and compatibility checks. Run the affected focused benchmarks separately.
Use the full desktop smoke suite for resize coverage.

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
