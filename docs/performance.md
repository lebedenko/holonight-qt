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
| `perf:quick-resize` | [Incremental Quick window and panel resizing](#quick-resize-and-layout). |
| `perf:recycling` | [Matched Quick delegate scrolling](#quick-delegate-recycling) with pooling enabled and disabled. |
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

### Widgets window resizing

Build with `task perf:build`. Use a quiet Wayland session that honors client
sizes. For private headless Labwc, follow the precautions under menu dismissal.

```sh
python3 benchmarks/scrolling.py --resize --smoke
python3 benchmarks/scrolling.py --resize
```

The [P4.4 study](performance-roadmap.md#p44--widgets-window-resizing)
shares the scrolling runner's fixed Dark configuration, plugin checks and
display checks. Each pass runs six rounds per page in fresh processes,
rotating Fusion, Fusion with HoloNight platform integration and full HoloNight.
Pass two reverses each round. Smoke runs one round per page offscreen at 125%.

The probe settles the Widgets demo on Input or Navigation at 900 × 680
logical pixels. It shrinks by 6 × 4 per step to 780 × 600 in 20 steps,
reverses and repeats for three cycles. W6 retains its original two sizes.
Each request waits for the first queued callback after a main-window paint.
Follow-up repaints within a step do not count as additional samples.
Reject unexpected widget or window sizes, display changes, incomplete
sequences and invalid times.

The printed directory contains `samples.jsonl` with requested actions,
observed sizes, 120 request-to-callback latencies and 119 callback intervals
per process. The `resize` summary reports process CPU and elapsed milliseconds
for the loop, median and nearest-rank p95 for both series (`latency_*` for
requests), and counts of intervals strictly longer than one or two refresh
periods. Console results are medians across processes. This unpaced test
measures application callbacks. It cannot count missed presentations or
reproduce compositor-driven interactive dragging.

In two 60 Hz headless Wayland passes, full HoloNight added 0.04–0.21 ms
to request p95 versus plain Fusion. It ran faster than Fusion with the
same platform plugin. Profiling found no change with a demonstrated 5%
CPU or elapsed-time saving, so P4.4 keeps production behavior unchanged.

### Widgets item-view scrolling

Build with `task perf:build`. Follow the private Labwc precautions below
for headless Wayland. Run on an otherwise idle host.

```sh
python3 benchmarks/scrolling.py --smoke
python3 benchmarks/scrolling.py
python3 benchmarks/scrolling.py --before "$before"
```

The default run measures the demo list, tree and table independently under
Fusion, Fusion with the platform plugin and full HoloNight. Each process
opens Navigation, enables per-pixel scrolling on one view and settles before
timing. It moves four logical pixels per step, 20 down and 20 up, three
times. The probe waits for a queued callback after each viewport paint.
W5 still jumps between endpoints. Smoke uses one cycle offscreen at 125%.

For the [P4.3 comparison](performance-roadmap.md#p43--widgets-item-view-scrolling),
supply the staged pre-change install root in `$before` with the same build
settings. The current probe drives both installs. This mode tests just the
list with platform integration and either style, alternating build order
over ten pairs and ten cycles per process in each of two passes.

The printed directory contains `samples.jsonl`. Summaries give the median
of each process statistic. CPU and elapsed cover the whole measured loop.
Paint intervals exclude the first step and use nearest-rank p95. Counts
use strict thresholds of one and two reported refresh periods without
slack. The unpaced loop measures callback throughput, with no compositor
presentation feedback.

### Widgets item-view interaction

After `task perf:build`, run the [P4.5 workload](performance-roadmap.md#p45--widgets-item-view-interaction)
on a quiet Wayland session. See the private Labwc precautions below.

```sh
python3 benchmarks/scrolling.py --interaction --smoke
python3 benchmarks/scrolling.py --interaction
```

The installed demo opens Navigation. Each process focuses one view and
repeats Down, Up, click the second item, click the first item. The tree
uses an expanded group and its first child. The table uses the Name
column. The probe checks visibility, current index, selection and zero
scroll offsets. W4 and W5 keep their original workloads.

Smoke runs 40 actions per process offscreen at 125%. Each full pass runs
six rounds per view, rotating A/B/C and reversing each round in pass two.
The runner saves raw actions and intervals in `samples.jsonl`. Each process
reports CPU for 120 inputs, median and nearest-rank p95 for 120 input
latencies and 119 callback intervals. Latency starts immediately before
QtTest dispatch and ends at the queued callback after viewport painting.
The loop is unpaced and excludes physical input and presentation latency.

### Widgets menu and combo popups

Use `task perf:build` and `python3 benchmarks/modal_dialog.py --popups --smoke`
for six offscreen checks at 125%. Without `--popups` the runner keeps the
message-box workload. The [P4.6 comparison](performance-roadmap.md#p46--widgets-popup-interaction)
measures the installed demo's File menu and non-editable combo separately.

QtTest sends keys inside the process. On headless Wayland, Qt also needs
a native input serial to open a grabbed popup. Run on a quiet host with
Sway, wtype, D-Bus and NumPy. This private session attaches a keyboard,
then sends Shift once to each newly mapped demo before sampling. Keep
these rules out of the desktop compositor. Choose an available CPU for
`taskset` and keep it fixed across both passes.

```sh
(
  set -eu
  unset DISPLAY WAYLAND_DISPLAY SWAYSOCK LABWC_PID HYPRLAND_INSTANCE_SIGNATURE
  unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME
  XDG_RUNTIME_DIR="$(mktemp -d)"
  export XDG_RUNTIME_DIR HOME="$XDG_RUNTIME_DIR"
  export WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 QT_SCALE_FACTOR=1
  cat >"$HOME/jobs" <<'JOBS'
sleep 0.5
taskset -c 6 python3 benchmarks/modal_dialog.py --popups
swaymsg exit
JOBS
  cat >"$HOME/config" <<'SWAY'
xwayland disable
for_window [app_id="^holonight_widgets_demo$"] floating enable, border none, exec wtype -s 100 -k Shift_L
exec wtype -s 240000
exec sh "$HOME/jobs"
SWAY
  dbus-run-session -- timeout 230 sway -c "$HOME/config"
)
```

Require 36 records in `samples.jsonl` and 12 summaries. Each pass rotates
A/B/C through three fresh processes per case and popup. Pass two reverses
each round. Save the first cycle separately and exclude the first three
cycles from the median and nearest-rank p95 of the next 20.

Opening starts with Alt+F or Alt+Down. Opening, Down and Up end at the
first queued callback after the menu or combo viewport paints. Check
exposure and the expected active item before continuing. Escape to Hide
and Hide to verified focus on the original combo are separate phases.
The latter includes a second Escape when the menu bar remains active.
Allow 150 ms between Wayland cycles outside those phases. Each phase
records elapsed and process CPU time. These callbacks cannot measure
presentation or physical keyboard latency.

### Widgets menu dismissal

Build the current desktop probe with `task perf:build`. Supply two staged
install roots containing the Widgets demo in `bin/` and the HoloNight
platform and style plugins in `lib/qt6/plugins/`. Both use the same probe
from `build/profile`. For the [P4 comparison](performance-roadmap.md#p4--interaction),
use `179673d` before and `6bd62da` after, built with identical settings.

For headless Labwc runs, unset inherited `LABWC_PID`, use a private
`XDG_RUNTIME_DIR` and track the child PID. Use `labwc -S` to let the
compositor exit when the benchmark finishes. Never use `labwc -e` from
the desktop environment. It can end the desktop session even when the
Wayland socket points to the benchmark. If cleanup is necessary, verify
the private child process before signaling it.

```sh
python3 benchmarks/menu_dismissal.py "$before" "$after" --smoke
python3 benchmarks/menu_dismissal.py "$before" "$after"
```

Smoke runs two cycles per condition offscreen at 1.25×. The full run uses
one Wayland display and a fixed HoloNight Dark appearance. Each pass rotates
the four build/path combinations through four rounds of fresh processes.
Pass two reverses each round. Each process clicks Feedback from Input 50
times, either directly or immediately after opening File and pressing Escape.
The return click resets the tab. The driver checks the action sequence and
writes raw records to `samples.jsonl` in the printed directory.

Only the Feedback click through the main-window paint callback contributes
to the summary. The driver prints the median across processes for each
process statistic, with elapsed time (`ms`, `p95_ms`) and process CPU
(`cpu_ms`, `p95_cpu_ms`) reported separately. The p95 is the 48th sorted
sample of 50. These timings exclude the menu actions themselves and end
before any guarantee of presentation.

### Widgets modal dialogs

Use the same profile build, NumPy and Labwc precautions as above. Smoke
runs three warm-ups and two measured opens per configuration offscreen at
125%. For the full [P4.1 study](performance-roadmap.md#p41--widgets-modal-dialogs),
stop builds and profilers first. The subshell isolates the compositor from
the desktop. Keep the printed samples directory for analysis.

```sh
task perf:build
python3 benchmarks/modal_dialog.py --smoke
(
  unset DISPLAY WAYLAND_DISPLAY LABWC_PID XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME
  XDG_RUNTIME_DIR="$(mktemp -d)" || exit 1
  export XDG_RUNTIME_DIR
  export HOME="$XDG_RUNTIME_DIR" WLR_BACKENDS=headless WLR_RENDERER=pixman
  export WLR_LIBINPUT_NO_DEVICES=1 QT_SCALE_FACTOR=1
  dbus-run-session -- labwc -C "$XDG_RUNTIME_DIR" -S "python3 benchmarks/modal_dialog.py"
)
```

A uses Fusion alone, B adds the HoloNight platform theme and C also
selects the HoloNight style. Each round launches three fresh Widgets demos.
Pass one runs ABC, BCA, CAB. Pass two reverses each round. Check for six
summary lines and 18 records in `samples.jsonl`. Each record includes the
Feedback tab selection and all 23 opens, including three warm-ups excluded
from statistics. Each summary reports the median of three process medians
and the median of three process p95s (19th sorted value of 20) for each
phase in elapsed and process CPU milliseconds.

Setup starts at the programmatic button click and ends on delivery of
the information box's Show event. Paint ends at the first queued callback
after the box's first Paint event. This includes event-loop scheduling and
can include child painting. It does not measure compositor presentation.
After a 50 ms timer the probe clicks OK and times the return from the
original click. The timer and 80 ms between opens are outside these phases.

## Quick resize and layout

Build the staged applications and probes with `task perf:build`. Run
`task perf:quick-resize -- --smoke` for one offscreen process per case.
For timing, use a quiet host and a private floating Wayland desktop. Keep
builds, profiling and verification outside the measurement session.

```sh
(
  unset DISPLAY WAYLAND_DISPLAY LABWC_PID XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME
  XDG_RUNTIME_DIR="$(mktemp -d)" || exit 1
  export XDG_RUNTIME_DIR HOME="$XDG_RUNTIME_DIR"
  export WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1
  dbus-run-session -- labwc -C "$XDG_RUNTIME_DIR" \
    -S "sh -c 'taskset -c 6 task perf:quick-resize -- --desktop; labwc -e'"
)
```

Check for a completed `summary.json` beside `raw.jsonl` under
`build/perf/quick-resize-*`. The session exits through Labwc, so the shell
status alone cannot establish success. Repeat with `--desktop --diagnostics`
to collect separate `diagnostics.jsonl` records and PNGs at steps 10, 20
and 40. The offscreen smoke mode also accepts `--diagnostics`.

The staged Quick demo runs Input and Text. The gallery runs Surfaces &
Elevation and Settings & Feedback. A uses Fusion without platform
integration, B uses Fusion with the HoloNight platform theme and C uses
full HoloNight. Each page settles at 1000 × 660. Twenty requests shrink
the window by 10 × 4 each to 800 × 580, then twenty reverse the path.
W6 retains its alternating sizes.

The scene probe uses B and C with an 800 × 600 window. Only the panel
changes width, from 760 to 360 and back in increments of 20. Compare
anchors, standard controls in a column layout, forms with supporting
text and loaded editors, and inline and stacked settings with optional
leading content. Content, wrapping, paint coverage and object trees
differ. Subtracting timings cannot isolate a binding or a layout pass.

Each process warms up for one cycle and measures three. Each workload
rotates case order for six rounds, reversing each round in pass two.
The runner checks staged plugin origins, style, software backend, scale
1, 60 Hz, output, dimensions and sequence completeness. Both probes use
the basic loop and one outstanding request. A swap counts only after
synchronization at the target geometry. The final warm-up swap anchors
the first interval. The synchronous call ends before the explicit update.
Process CPU includes event delivery and probe bookkeeping.

Raw steps contain width, height, synchronous call duration, request to
swap latency and successive swap interval in milliseconds. The summary
takes medians of independent process statistics, including nearest-rank
p95, strict counts above one and two refresh periods, and separate
shrinking and growing distributions. These callbacks do not establish
presentation times. See the [results](performance-roadmap.md#p48--quick-resizing-and-layout).

Diagnostics sample window QObject descendants after each swap and count
notifications on the original visual tree. Hidden geometry refers to
items initially invisible. Loader counts track completions and destruction
of initially loaded items. Layout geometry, pending polish immediately
after requests, wrapped items at the end and line-count changes are
proxies for work. They miss transient objects between samples and
reevaluations that leave values unchanged.

Validate with `python3 -m unittest discover -s benchmarks` and
`ctest --preset dev -R 'quick_resize|shared_rendering|delegate_rendering'`.
For threaded rendering, run the following after `task build`. The two
batch thresholds hold grouping stable across fresh and resized scenes.
With default Mesa batching, Fusion at 150% showed differences in glyph
edges and slider shading despite matching geometry. The software tests
require exact pixels. OpenGL allows one RGB level of variation with
unchanged alpha for up to 64 pixels, or two image widths for the Fusion
slider gradient. The default batching discrepancy remains a limitation.

```sh
for style in Fusion Holonight; do
  for scale in 1 1.25 1.5 2; do
    QT_QPA_PLATFORM=xcb QT_QPA_PLATFORMTHEME= QT_STYLE_OVERRIDE= \
      QT_QUICK_CONTROLS_STYLE=$style QT_SCALE_FACTOR=$scale \
      QT_QUICK_BACKEND=rhi QSG_RHI_BACKEND=opengl QSG_RENDER_LOOP=threaded \
      QSG_RENDERER_BATCH_NODE_THRESHOLD=10000 QSG_RENDERER_BATCH_VERTEX_THRESHOLD=1000000 \
      LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 QSG_NO_VSYNC=1 \
      xvfb-run -a build/dev/tests/holonight_runtime_composite_tests \
      '--gtest_filter=QuickResize.*' || exit 1
  done
done
```

For attribution, build a separate QML debug probe and trace the settings
fixture. Use the release profiling build for native instruction counts.
These runs include warm-up. QML tracing also includes startup.

```sh
cmake --preset profile-qml
cmake --build --preset profile-qml --target profile_quick
PYTHONPATH=benchmarks python3 - <<'PY'
import subprocess
from pathlib import Path
from probe import BASE, prepare
out = BASE / "resize-profile"
out.mkdir(exist_ok=True)
cmd, env, _ = prepare(out, "quick-resize", "settings", "explicit", "quick", False, False)
cmd[-1] = Path("benchmarks/QuickResize.qml").resolve()
env.update(QSG_RENDER_LOOP="basic", PERF_DIAGNOSTIC="1", QT_SCALE_FACTOR="1")
subprocess.run(["qmlprofiler", "-o", out/"settings.qtd",
                "build/profile-qml/benchmarks/profile_quick", *cmd[1:]], env=env, check=True)
subprocess.run(["valgrind", "--tool=callgrind", "--toggle-collect=QuickResize::measure*",
                f"--callgrind-out-file={out}/settings.calls", *cmd], env=env, check=True)
PY
```

## Quick delegate recycling

Build the staged probes with `task perf:build`. Run `task perf:recycling -- --smoke`
for one offscreen traversal pair per configuration. The full desktop study
runs two passes, six fresh processes per configuration per pass. Run it on
a quiet host with a fixed CPU, compositor, renderer and scale. For example,
this private Labwc session uses CPU 6 and software rendering.

```sh
(
  unset DISPLAY WAYLAND_DISPLAY LABWC_PID XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME
  XDG_RUNTIME_DIR="$(mktemp -d)" || exit 1
  export XDG_RUNTIME_DIR HOME="$XDG_RUNTIME_DIR"
  export WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1
  export QT_SCALE_FACTOR=1 QT_QUICK_BACKEND=software
  dbus-run-session -- labwc -C "$XDG_RUNTIME_DIR" \
    -S "sh -c 'taskset -c 6 python3 benchmarks/recycling.py --desktop; labwc -e'"
)
```

The runner rotates eight cases by one slot each round and reverses each
round in pass two. Fusion and Holonight both use the HoloNight platform
theme and Dark appearance. Compare each delegate with itself. Standard
`ItemDelegate` runs under both styles. The two-line and rich `HnListDelegate`
cases run under Holonight. Each pair differs only in `ListView.reuseItems`.

The [fixture](../benchmarks/Recycling.qml) uses 1,000 model records, an
800 × 600 viewport, zero cache buffer and fixed 48-unit rows (72 for rich).
Each process scrolls from 0 to 1,440 and back twice in 24-unit steps, waiting
for a swap after each step. The first traversal warms the pool. The second
supplies the 120 synchronous call durations and callback intervals. The
first measured interval starts at the last warm-up callback. A frame
callback does not establish presentation time.

Keep the printed directory and its 96 `samples.jsonl` records. Times are in
microseconds. `create_us` covers root construction, `first_frame_us` includes
startup and `initial` counts delegates through that frame. Process CPU and
elapsed time cover the measured traversal through deferred deletion.
Lifecycle counts are deltas since warm-up. Peak and final counts include
pooled and current rows. The summary takes medians across processes,
including the median of process medians and the median of nearest-rank
p95s (114th of 120). Discard incomplete runs, geometry changes and runs
without actual reassignment.

For separate instruction profiles, use Callgrind on the generated rich
cases. This includes both traversals and excludes startup. Keep the
instrumented samples out of timing results.

```sh
PYTHONPATH=benchmarks python3 - <<'PY'
import subprocess
from pathlib import Path
from probe import prepare
from recycling import fixture

out = Path("build/perf/recycling-profile").resolve()
out.mkdir(parents=True, exist_ok=True)
for reuse in (False, True):
    scene = fixture(out, "rich", reuse)
    cmd, env, _ = prepare(out, "recycling", scene, "explicit", "quick", False, False)
    env.update(PERF_DIAGNOSTIC="1", QT_SCALE_FACTOR="1")
    calls = out / (scene + ".calls")
    subprocess.run(["valgrind", "--tool=callgrind",
                    "--toggle-collect=(anonymous namespace)::recycle(QQuickWindow*, QJsonObject&)",
                    f"--callgrind-out-file={calls}", *cmd], env=env, check=True)
    with (out / (scene + ".txt")).open("w") as report:
        subprocess.run(["callgrind_annotate", "--inclusive=yes", "--auto=no",
                        "--threshold=100", calls], stdout=report, check=True)
PY
```

Run the correctness matrix separately after `task build`.

```sh
python3 -m unittest discover -s benchmarks -p test_recycling.py
ctest --preset dev -R holonight_delegate_rendering --output-on-failure
QT_QPA_PLATFORM=xcb QT_QPA_PLATFORMTHEME= QT_STYLE_OVERRIDE= \
  QT_QUICK_CONTROLS_STYLE=Holonight QT_QUICK_BACKEND=rhi QSG_RHI_BACKEND=opengl \
  QSG_RENDER_LOOP=threaded LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a \
  build/dev/tests/holonight_runtime_composite_tests --gtest_filter=DelegateRendering.*
```

Offscreen tests compare whole windows exactly across both styles, Dark,
Light and Frost, Inter 10 and 16 pt, LTR and RTL and scales 1, 1.25, 1.5 and 2.
The 16 pt two-line case gets 72 units to prevent text overlapping adjacent
rows. The threaded check uses native glyph rasterization to stabilize text
antialiasing and permits a one-level RGB rounding difference in at most 64
pixels per frame. See the [results](performance-roadmap.md#p47--quick-delegate-recycling).

## Control and icon creation

The [P2 study](sdd/control-creation/README.md) measured 5.04% and 5.38% faster
initial creation of Buttons & Actions after caching icon palettes. P4 will
check first interaction timing. Use the same Labwc host and
NumPy dependency as P1. Run the profile preset with the P2 harness present
on both sides. Install the original twice into fresh directories before
editing the provider. Keep these stages unchanged.

```sh
task perf:build
cmake --install build/profile --prefix "$PWD/build/perf/p2-original"
cmake --install build/profile --prefix "$PWD/build/perf/p2-repeat"
cmake --preset profile-qml
cmake --build build/profile-qml --target profile_quick
task perf:control-creation -- --baseline build/perf/p2-original --diagnose mixed
task perf:control-creation -- --baseline build/perf/p2-original --diagnose named
task perf:control-creation -- --baseline build/perf/p2-original --candidate build/perf/p2-repeat --scene mixed
```

Diagnostics require Valgrind, strace and qmlprofiler. Inspect inclusive
instructions in `inclusive.txt`, event ranges and lookup outcomes in
`attribution.json`, and path accesses in `files`. Run diagnostics separately
from timing. Rebuild and install the candidate with the same configuration.
Check every changed library. The example permits only the Core QML module.

```sh
cmake --build --preset profile
cmake --install build/profile --prefix "$PWD/build/perf/p2-trial"
set -- --baseline build/perf/p2-original --candidate build/perf/p2-trial \
  --changed lib/qt6/qml/Holonight/Core/libholonight_core_qml.so
task perf:control-creation -- "$@" --smoke --scale 1
task perf:control-creation -- "$@" --smoke --scale 1.25
task perf:control-creation -- "$@" --smoke
task perf:control-creation -- "$@"
task perf:application-startup -- "$@"
task perf:control-creation -- --report build/perf/creation-<run-id>
```

Offscreen smoke compares PNGs at the requested scale. Native smoke verifies
the desktop. The full comparison opens 3,192 windows and can take well over
an hour. Repeat `--scene NAME` to split the matrix into independent runs.
Leave the desktop quiet. The harness records warm-ups at index −1, then
reuses private caches within a pass, build, style and workload. Each fresh
process creates 25 pages. The initial page is measured separately from the
median of the next 24. C selects HoloNight and B selects Fusion with the
same platform theme and shared controls.

Keep `metadata.json` and `samples.jsonl` together for offline replay.
Positive `improvement_pct` in `report.json` means a reduction relative to
baseline, the opposite sign to P1's candidate-minus-baseline results.
`lifecycle.json` reports absolute growth and additional candidate growth
in KiB or objects. Inspect both passes, including the second half of each
process. Smoke, diagnostics and partial matrices cannot qualify a change.

## Installed application startup

[P1](sdd/application-startup/README.md) found a 49 ms cold style difference
in the installed Quick demo. The split platform plugin improved warm Widgets
medians but failed the second confidence interval and changed late Quick
style selection. Production style selection remains unchanged. See [P2](#control-and-icon-creation)
for the separate icon palette measurements.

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

## Physical Wayland presentation (P4.9)

See the [measurement design](sdd/wayland-presentation/README.md) for the
trajectory, timing boundaries and paired decision rule. Build with the Qt
Wayland scanner, wayland-protocols and libwayland client development files.
Run the checks before opening the physical desktop preflight.

```sh
python3 -m unittest discover -s benchmarks
task perf:build
task perf:presentation -- --smoke
task test
task check
task perf:presentation -- --preflight
# After a successful preflight, reserve a quiet desktop window.
task perf:presentation -- --desktop
task perf:presentation -- --report build/perf/presentation-<run-id>
```

Smoke exercises software rendering at 100% and 150% offscreen. It checks
state and callbacks without drawing timing conclusions. Preflight opens
the staged applications on Labwc, first with separate Wayland client
traces and then without tracing. Use the physical DP-1 output at 3840 ×
2160, 59.997 Hz, 150%, adaptive sync disabled, NVIDIA GTX 1660 SUPER
620.85.02, Qt 6.12.1, OpenGL ES 3.2 and monotonic wp_presentation v2.
The runner calls nvidia-smi, wlr-randr, wayland-info, pgrep and pkg-config.
Keep power, CPU affinity and output settings unchanged. Avoid builds,
profiling, screenshots and user interaction during collection. Keep the
screen unlocked with the test window visible.

The runner checks at least 75% host CPU idle over half a second before
each round and across each launch. An invalid member retries the entire
triple up to three attempts. Inspect attempts.jsonl and per-launch logs
for rejections. Session and build metadata, schedule.json, samples.jsonl
and report.json / report.md stay under the printed build/perf directory.
Replace the run ID above to regenerate both reports offline. Only the full
two-pass run supports a decision.

## Quick Navigation scrolling (P4.10)

Use the [experiment design](sdd/quick-scrolling/README.md) and the P4.9
physical desktop settings above. Run from the component root. Keep all
builds, checks and captures outside quiet windows.

```sh
task perf:build
task perf:quick-scrolling -- --smoke
task perf:quick-scrolling -- --preflight
# Reserve a quiet window for diagnostics and screening.
task perf:quick-scrolling -- --diagnostics
task perf:quick-scrolling -- --desktop
task perf:quick-scrolling -- --report build/perf/quick-scrolling-<run-id>
```

Smoke checks software callbacks at 150%. Physical preflight cross-checks
Wayland commits with feedback IDs and exercises baseline, reuse and full
buffer counters. Each invocation calibrates A/B/C with fresh copies of the
Navigation fixture using Qt's default buffer. Calibration rows stay in samples.jsonl and are excluded from
comparisons. G0 and G1 use the installed demo. G2 and G3 use C's original
viewport width and the common viewport height. The fixture loader reads
a generated copy of demo/Main.qml with only Navigation overrides. Use
fixture V0 as the reference for V1–V5 to match the loader and QML path.
Compare native G0 with the fixture matching its policy (V0 at the
baseline, V3 after optimization) to check for loader effects.

Diagnostics add delegate serials, lifecycle events, visible and instantiated
indices, list polish state and private/PSS snapshots. Compare the same
direction and phase across processes. An event belongs to the interval
since the previous snapshot. Asynchronous creation may follow the scroll
that requested it. Geometry notifications are observable changes, and
render-end to swap includes submission and waiting. Neither measures
internal layout or GPU execution directly. Use diagnostic timings only
to locate work. Screen with the uninstrumented delegates. Inspect
report.json for per-process statistics, slow-frame stage durations and
counter availability. Read attempts.jsonl before interpreting retries.

After screening, reserve another quiet window for one or two selected
policies. For example, to confirm reuse and full buffering, use

```sh
task perf:quick-scrolling -- --desktop --confirm V1 V4
```

Run `python3 benchmarks/quick_scrolling_checks.py V1` (substitute the
selected policy) outside the timed window. This compares offscreen
Navigation crops at the top, midpoint and end with fixture V0 for both
styles, four scales and native and 18 pt delegates. Inspect large-font
crops for clipping already present in the baseline. It also checks
pointer and keyboard selection, scrollbar tracking and 100 repeated
layout cycles in C at 150%. Forced layouts exercise retention only.

V2 is diagnostic only. Compare each pass separately. Negative paired
differences favor lower latency. Apply all resource, visual and interaction
gates in the design before committing a demo change. Preserve the baseline
installation before rebuilding any candidate. For final validation in
another quiet window, use the saved installation root containing bin and lib.
With `--original`, diagnostics sample private memory and PSS in six
matched rounds per case with the actual binaries. The separate desktop
comparison uses two passes and skips memory sampling.

```sh
cp -a build/perf/prefix build/perf/original-6dc74f1
# After staging the verified candidate and completing automated checks
task perf:quick-scrolling -- --diagnostics --original build/perf/original-6dc74f1
task perf:quick-scrolling -- --desktop --original build/perf/original-6dc74f1
```

## P5 idle resources

Run these from the component root. The dedicated runner leaves the existing
idle and desktop W7 scenarios unchanged. Keep the original staged prefix
before rebuilding a candidate. For the e845bc9 investigation this copy
already exists in the coordinated working directory.

```sh
task perf:build
task perf:idle-resources -- --smoke
task perf:idle-resources -- --preflight
cmake --preset profile-qml
cmake --build --preset profile-qml --target idle_fixture
task perf:idle-resources -- --diagnostics
task perf:idle-resources -- --refresh --original build/perf/original-e845bc9
task perf:idle-resources -- --report build/perf/idle-resources-RUN_ID
```

Smoke exercises the driver offscreen. Preflight opens the three installed
applications together for about 35 seconds under full HoloNight. It checks
the P4.10 Labwc desktop, driver, Qt, CPU affinity, governors, thread
identities, scheduler fields, system manager, polkit, HoloNight graphical
agent and service availability. It leaves the setting alone. Check
environment.json and rejected.jsonl. A successful preflight with
counter_present false still needs a separate authorized window to enable
and calibrate counters.

Diagnostics require strace, GDB with Python, local symbols and qmlprofiler.
Run them separately from physical timing. The event matrix uses three
fresh processes per configuration, 5 s settling and 20 s observation, with
up to eight offscreen processes at once. The additional syscall, debugger
and QML traces are separate attribution checks. The watcher uses its own
configuration directory. The observer counts GUI-thread timer deliveries
by owner, connects to provider revision signals, records running properties
and checks frame swaps. A running property alone does not prove animation
work. The dispatcher count includes a boundary signal. Suppressed rows stop
the provider timer only in those disposable processes and cannot demonstrate
correct refresh behavior. Keep the idle observer plugin out of normal plugin
paths. The icon trace includes startup lookups and creates its own worker.
Use bounded GDB calls for settled image requests. QML counts include only
binding starts between idleBegin and idleEnd in the profiled fixtures.

The optional refresh check alternates original and staged Core modules
in 12 fresh pairs for each loading mode. It changes only the fallback
theme immediately after the 200 ms timer fires, then measures time to a
frame with the new resolved name. This exercises the long end of the
sampling interval. Check pixel correctness separately in the QML tests.

### Physical windows

Use a quiet desktop and request explicit approval **for each window**.
Run as the desktop user. Check the prerequisites in environment.json.
With statistics off, all must be true. Preflight cannot prove that
authentication will succeed. Keep the desktop quiet after authenticating.
No persistent service, policy, tracing or power changes are needed.

```sh
# Baseline only after preflight and automated checks
task perf:idle-resources -- --desktop
# Only for an independently justified candidate, after separate approval
task perf:idle-resources -- --desktop --original build/perf/original-e845bc9
```

The terminal prompt applies to one run. If statistics are already enabled,
the runner leaves them enabled. Otherwise approve one graphical systemd
request for `holonight-idle-schedstats.service`. Only system executables
run as root. The service sets `kernel.sched_schedstats=1` with sysctl,
waits on the collector pipe with cat and restores 0 in ExecStopPost.
Closing the pipe triggers cleanup even if the collector dies. The service
and runner limit baseline collection to 12 minutes and comparison to 20,
including retries. A further window requires fresh approval.

Calibration requires zero wakes while blocked and exactly 20 synchronized
pipe wakes. Check original, final, termination and restored in environment.json.
A failed or unverified restoration is critical. After an uncatchable exit
or failed verification, check that the unit is inactive and compare
`sysctl -n kernel.sched_schedstats` with the recorded original immediately.
Have an authorized operator correct any mismatch before continuing.
Only complete, calibrated, verified desktop schedules qualify for paired
decisions. Check eligible in summary.json and review correctness separately.

Allow about 10–12 minutes for two passes of three rotating A/B/C rounds.
A uses Fusion without integration, B enables integration and C adds the
style. O selects the preserved full installation for the six matched
pairs per pass in validation (16–20 minutes). The seat helper needs
ext-idle-notify-v1 version 2. Interaction, less than 75% host idle, changed
hardware, exits or unstable counters invalidate a whole round. Each
round allows three attempts. No Qt diagnostic plugin runs in timed groups.

The ignored run directory contains schedules, environment.json,
samples.jsonl, rejected.jsonl, summary.json and report.md. Keep raw thread
IDs and start ticks together. Timeslices, voluntary switches and dispatcher
signals cannot substitute for calibrated scheduler wakeups. Groups receive
one vote. Paired estimates use the median of within-round savings and 5,000
bootstrap resamples per pass with seed 20261224. Check both passes and
all [acceptance safeguards](sdd/idle-resources/README.md) before a change.
The eight-hour extrapolations assume constant idle rates. CPU idle-state
deltas and readable package energy are system-wide context. Do not infer
watts, battery runtime or battery-life percentages from these process counts.

### Interpreting the P5 suppression experiments

For the [P5 decision](performance-roadmap.md#recoverable-work-and-closure)
use the physical A/B/C groups for direct wakes. To isolate CPU cost,
use disposable copies of the profile installation outside physical timing.
Relink Core with the same flags for each of three variants. Keep one
unchanged, replace the timeout callback's artwork read with its captured
revision in another, and omit the provider timer start in the third.
Leave initial resolution intact. Check each process maps its intended
Core library before sampling.

Launch the Quick demo and gallery offscreen at scale 1 under C for each
variant, six processes together. Rotate variant launch order over three
rounds and reverse each order in pass two. Allow 5 s settling, then
sample process CPU clocks for 20 s with stable thread identities. Sum
both applications before subtracting each variant from the same round's
control. Use the median difference per pass. Keep these modified copies
out of installed paths. They deliberately disable refresh behavior and
cannot establish candidate correctness.

## Object lifecycle and long sessions (P6)

The [lifecycle study](sdd/object-lifecycle/README.md) uses Linux procfs,
NumPy, Labwc, wlr-randr and dbus-run-session. Diagnostics also use GDB,
Valgrind and vgdb. On hosts with stripped glibc loaders, make matching
debug symbols available for Memcheck. The driver uses a local debuginfod
cache at `build/perf/p6-debug` or the specified `DEBUGINFOD_CACHE_PATH`.
On this Arch host, `DEBUGINFOD_CACHE_PATH="$PWD/build/perf/p6-debug" debuginfod-find debuginfo /lib/ld-linux-x86-64.so.2`
populated the cache before collection. Run from the component root. The driver starts a private
headless session, sets the output and waits for the session child to finish.
It needs permission to create local sockets. No desktop exit command,
scheduler changes or installation outside the build tree are needed.

```sh
task perf:build
task perf:lifecycle -- --smoke
task perf:lifecycle -- --preflight
task perf:lifecycle -- --baseline
task perf:lifecycle -- --diagnostics
task perf:lifecycle -- --extended BASELINE_DIRECTORY
task perf:lifecycle -- --report RUN_DIRECTORY
```

Smoke exercises one complete cycle per application and integration case.
Preflight repeats it to verify that targets remain reachable after teardown.
Keep the staged installation unchanged through baseline and extension.
The extension reads the baseline report and repeats flagged applications
with all three controls. Allow several hours and keep other workloads quiet.
The diagnostics include deliberate retention and bounded reuse controls.
Timing and memory comparisons exclude these instrumented processes.

The printed directory under `build/perf/` contains metadata and a regenerable
`summary.json`. Inspect `raw.jsonl` for each process's `points` and `steps`.
The last two points repeat the final cycle with `idle` set to 1 and 5 seconds.
Memory units are KiB. Action and process CPU durations are milliseconds.
Each rejected round goes to `rejected.jsonl`. Diagnostic runs store separate
fixture, owner and scale records, cache counters and profiler output.
Report mode reads saved files without launching applications.

For a justified production candidate, save the original prefix before
editing. For example, on the original commit after `task perf:build`,
use a new destination and preserve symlinks.

```sh
cp -aT build/perf/prefix build/perf/original-9ac04d4
chmod -R a-w build/perf/original-9ac04d4
```

After staging the candidate, use
`task perf:lifecycle -- --original build/perf/original-9ac04d4`.
Append `--long` for confirmed long-session growth. The original and
candidate use the same probe. Review paired intervals by pass and check
the ownership, correctness and idle gates in the design before accepting
a change.
