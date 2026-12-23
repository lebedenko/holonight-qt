# Deferred Quick Controls discovery

## Scope

The [startup study](../platform-startup/README.md) found 5.09–5.42 ms of
potential savings. This Linux experiment measures the cost of keeping Quick
out of non-Quick clients while preserving automatic style selection for
clients that load it later. Only the profile build creates these targets.
The staged production plugin at revision `7c42a66` serves as the baseline
and delegate. The prototype has no install rule or public interface.
The [engine-free study](../platform-discovery/README.md) reuses the probes
with a resolver that leaves application configuration untouched.

## Selection and risks

The split plugin uses the same theme implementation and pixmap. It inspects
the process with `dl_iterate_phdr`. Already loaded Qt Quick or QML libraries
send selection directly to production. Otherwise an explicit non-default
style skips discovery. Default, existing application configuration and
uncertain layouts go through production. A retained `QPluginLoader` opens
the canonical sibling production path. The driver checks both mappings
when delegation is expected.

For implicit selection, accept only the canonical staged QML directory as
a single `QML_IMPORT_PATH`, with no legacy path. Check the application
directory and both higher-priority resource roots for shadows following
[Qt import precedence](https://doc.qt.io/qt-6/qtqml-syntax-imports.html).
Require readable local qmldirs and adjacent plugins for Holonight, Core,
Controls and impl. Delegate ambiguous cases, including multiple paths and
plugin applications. This intentionally limits coverage. An installation
reached through Qt defaults alone will still incur the production cost.

Only this benchmark may register the binary resource containing
`:/qtquickcontrols2.conf` with `Style=Holonight`. Applications can observe
it even if they never load Quick. Registration lasts for the process and
can also affect later resources using the same name. An application-owned
configuration already present at startup takes precedence. No files or
environment variables are changed by the plugin.

## Local reproduction

Run from the component root with an idle desktop. Each full run rotates
30 cases over 30 rounds. Leave Wayland windows visible. Run diagnostics
separately from timing.

```sh
task perf:build
python3 benchmarks/test_report.py
python3 benchmarks/test_split.py
task perf:platform-split -- --desktop
task perf:platform-split
task perf:platform-split -- --desktop
task perf:platform-split -- --trace
for kind in gui quick late; do
  for style in productionAuto splitAuto; do
    for tool in loader perf callgrind; do
      python3 benchmarks/trace.py "$tool" controls --kind "$kind" --style "$style"
    done
  done
done
```

Each invocation prints a directory under `build/perf/`. Inspect
`dependencies.json`, `samples.jsonl`, `report.md` and the separate
`platform-split-files.json` from strace. Reports separate the initial
process from the remaining 29 without flushing caches. They give median,
nearest-rank p95, maximum and population standard deviation. Paired rows
subtract production from split within each round.

The clock starts just before application construction, after executable
loading. Immediate Quick and hybrid executables link the same shared scene
that the GUI-only late probe opens with `QLibrary`. All render a Button and
TextField. First frame includes construction through the swap notification.
Late initialization starts before opening the library. Engine construction,
component compilation and object creation are timed separately. The parent
samples procfs while the scene is alive. Only diagnostic processes pause
before loading Quick to inspect mappings and resource visibility.

## Measurements

Qt 6.12.1 RelWithDebInfo, Intel Core i9-14900HX, generic desktop identity,
60 Hz. Software (SW) used offscreen rendering. Wayland (WL) used OpenGL.
The four runs under `build/perf/` were WL A `20261223-133210-077766`,
SW A `20261223-133330-558563`, WL B `20261223-133417-264908` and
SW B `20261223-133536-436448`. Production and split used identical
executables within each pair. The additional split plugin search root
and extra mapped plugin for immediate Quick are part of the measured cost.

GUI and Widgets report construction. Other rows report cumulative first
frame. Automatic columns show **initial / median / p95 / max / σ** in ms,
with the last four statistics computed over repeats. Percentages compare
repeat medians for each selection. Negative means faster.

| Run | Probe | Production automatic | Split automatic | Auto | Explicit Holonight | Fusion |
|---|---|---|---|---:|---:|---:|
| SW A | gui | 19.65 / 8.70 / 12.72 / 13.86 / 1.85 | 1.92 / 1.91 / 2.94 / 3.21 / 0.60 | -78.0% | -80.6% | -83.5% |
| SW A | widgets | 8.80 / 12.43 / 15.26 / 16.22 / 2.45 | 1.75 / 2.55 / 3.17 / 3.63 / 0.59 | -79.5% | -81.3% | -79.6% |
| SW A | quick | 39.21 / 49.53 / 62.83 / 64.66 / 6.59 | 40.11 / 49.51 / 61.02 / 63.13 / 6.55 | 0.0% | +4.7% | +10.1% |
| SW A | hybrid | 42.80 / 46.97 / 57.10 / 57.88 / 5.48 | 40.46 / 47.78 / 64.13 / 65.63 / 8.87 | +1.7% | -0.1% | +5.2% |
| SW A | late | 60.64 / 54.69 / 66.51 / 71.53 / 7.64 | 62.98 / 51.28 / 62.12 / 63.40 / 5.99 | -6.2% | -1.1% | +1.6% |
| SW B | gui | 15.46 / 9.29 / 13.75 / 14.79 / 1.93 | 2.81 / 2.17 / 3.01 / 3.32 / 0.56 | -76.6% | -78.8% | -81.1% |
| SW B | widgets | 10.72 / 11.59 / 15.41 / 15.48 / 2.35 | 2.35 / 2.46 / 3.44 / 4.88 / 0.72 | -78.8% | -75.4% | -77.7% |
| SW B | quick | 41.08 / 49.45 / 60.74 / 62.11 / 6.10 | 54.02 / 49.14 / 60.36 / 64.37 / 6.14 | -0.6% | +6.3% | -3.7% |
| SW B | hybrid | 59.34 / 46.22 / 54.45 / 55.12 / 5.59 | 62.23 / 49.27 / 59.34 / 61.15 / 5.61 | +6.6% | +3.4% | +3.7% |
| SW B | late | 51.82 / 55.59 / 67.28 / 72.61 / 6.72 | 45.57 / 53.96 / 65.07 / 76.61 / 6.78 | -2.9% | -1.7% | +2.2% |
| WL A | gui | 18.36 / 13.29 / 21.73 / 25.14 / 3.62 | 3.46 / 3.70 / 7.74 / 8.88 / 1.50 | -72.2% | -72.1% | -71.7% |
| WL A | widgets | 12.73 / 17.10 / 25.11 / 28.03 / 4.73 | 5.28 / 3.78 / 7.32 / 10.18 / 1.67 | -77.9% | -73.2% | -66.8% |
| WL A | quick | 82.61 / 88.31 / 103.04 / 103.45 / 6.93 | 83.59 / 85.38 / 102.87 / 110.54 / 7.77 | -3.3% | -1.1% | +1.5% |
| WL A | hybrid | 85.88 / 85.91 / 105.83 / 115.14 / 8.85 | 79.04 / 84.47 / 89.37 / 92.75 / 3.77 | -1.7% | -3.1% | +10.2% |
| WL A | late | 86.60 / 90.17 / 106.69 / 106.74 / 7.08 | 88.67 / 89.72 / 104.08 / 105.15 / 8.05 | -0.5% | -3.5% | +6.0% |
| WL B | gui | 14.65 / 12.58 / 27.34 / 31.91 / 5.14 | 6.21 / 3.84 / 7.08 / 7.83 / 1.24 | -69.4% | -69.2% | -73.9% |
| WL B | widgets | 18.74 / 13.72 / 25.90 / 26.96 / 5.38 | 3.34 / 4.63 / 7.86 / 8.87 / 1.57 | -66.3% | -74.0% | -74.5% |
| WL B | quick | 109.21 / 84.99 / 97.63 / 98.08 / 6.10 | 82.42 / 83.81 / 94.48 / 119.66 / 8.23 | -1.4% | +5.6% | -3.3% |
| WL B | hybrid | 90.85 / 82.74 / 104.02 / 104.55 / 8.21 | 96.70 / 82.63 / 100.13 / 113.74 / 7.88 | -0.1% | +3.8% | +2.7% |
| WL B | late | 108.17 / 88.04 / 114.15 / 121.04 / 10.81 | 98.95 / 90.37 / 102.63 / 109.92 / 7.85 | +2.6% | -4.1% | -1.6% |

Automatic construction improved 66–80% for GUI and Widgets. The two
single-pass Fusion increases above 10% did not repeat. Automatic late
first frame ranged from 6.2% faster to 2.6% slower. Deferral moves real
work to the first Quick request. In particular, the later library load
now costs 6.62–7.94 ms versus 0.17–0.22 ms for production.

Automatic late-load repeat medians in ms, production → split. Initialization
includes rendering through swap and excludes application construction.
Medians of individual phases need not sum to the cumulative median.

| Run | Construction | Load | Engine | Compile | Create | Initialization |
|---|---|---|---|---|---|---|
| SW A | 8.49 → 2.16 | 0.18 → 6.62 | 0.59 → 1.01 | 19.86 → 18.28 | 23.13 → 21.70 | 44.41 → 49.07 |
| SW B | 11.62 → 2.28 | 0.17 → 7.23 | 0.62 → 1.11 | 18.22 → 18.85 | 23.72 → 22.64 | 43.13 → 51.36 |
| WL A | 14.36 → 4.36 | 0.21 → 6.66 | 0.65 → 1.11 | 15.87 → 16.90 | 43.56 → 43.78 | 74.08 → 83.01 |
| WL B | 13.81 → 4.56 | 0.22 → 7.94 | 0.69 → 1.29 | 15.35 → 20.64 | 42.90 → 43.09 | 72.24 → 86.01 |

Every timed process had one appearance watch. Eligible GUI and Widgets
processes mapped no Qt Quick or QML libraries. With automatic selection,
repeat median private memory fell by 1,564–1,960 KiB and PSS by
3,891–4,290 KiB. Immediate Quick and hybrid kept both plugins resident
and used 188–204 KiB more private memory. Late Quick added 4–24 KiB.
A separate software check of `/proc/PID/smaps` attributed 188 KiB of
private pages to the split plugin itself in both immediate clients.
That figure remained stable across three snapshots one second apart
while the probes waited for input (`split-residency.txt`). These short
snapshots cannot establish long-term growth.

## Compatibility

The 35 fresh-process pairs in `split-tests-20261223-133626-989147`
matched on Button and TextField context URLs, style, import order, final
Qt library and HoloNight module paths, and diagnostics after removing the
split decision marker. Each process also had the expected exact platform
plugin paths. Late probes recorded mappings immediately before loading
the shared scene. The split fast paths had no QML or Quick at that point.

* Immediate Quick, hybrid, late and relocated automatic selection produced
  Holonight. Imperative Fusion and explicit Fusion or Holonight won.
  Command-line Default produced Fusion. Environment Default produced
  Holonight, as did Default in a configuration.
* Empty and unrelated embedded or external settings preserved automatic
  Holonight. Application resource contents remained identical before and
  after loading Quick. The embedded fixtures used an application-owned
  RCC registered before constructing the application.
* Missing QML, missing qmldirs and each individually omitted plugin
  yielded Fusion. Shadows in the executable directory, either resource
  root or an earlier environment root yielded Fusion. A later shadow
  yielded Holonight. On this Qt build a legacy QML2 path shadowed the
  regular environment path. Delegation preserved that ordering.
* **Observable difference.** Production returned no Controls resource
  for implicit selection. The split fast path exposed its configuration
  before and after late loading, including when an imperative override
  later selected Fusion. Matching control origins do not eliminate this
  compatibility risk.

## Separate diagnostics and decision

Software automatic runs gave the following process totals. File operations
cover the strace interval before publishing the first result. The native
perf traces include the dynamic loader, with only 21 and 17 GUI samples.
Use them for attribution only. Callgrind and loader counts come from
separate invocations. The local trace directory index is `split-diag.log`.

| Probe | Final relocations, production → split | Callgrind million instructions | File operations |
|---|---:|---:|---:|
| GUI | 27,276 → 12,952 | 153.54 → 106.08 | 642 → 580 |
| Quick | 36,339 → 36,583 | 542.21 → 543.77 | 1,678 → 1,812 |
| Late | 36,351 → 36,357 | 538.39 → 531.53 | 1,673 → 1,727 |

**Keep the resource fallback experimental.** The repeatable construction
savings justify pursuing deferred loading. All measured style and timing
gates passed, but the gains apply to a verified import layout, and the
process-wide resource changes application-visible state. Production use
would require an explicit decision on ownership of that configuration
and testing with applications that register resources later. Investigate
engine-free discovery next if the resource change is unacceptable.
Preserve production selection on uncertain paths and retain the late-load
matrix for any successor.
