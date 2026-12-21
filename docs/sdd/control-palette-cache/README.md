# ControlPalette cache

Repeated reads during Quick control creation rebuilt the theme palette and
resolved every semantic color. The goal is to reuse both results while keeping
the existing QML properties, synchronous updates and exact RGBA semantics.

## Decisions

* Stage A lazily builds a QPalette from the instance's tokens. Reads before
  component completion use the initial tokens. Completion and subsequent
  palette notifications resolve fresh tokens and repopulate the same
  QQuickPalette object. Disabled styling still checks explicit brush masks
  on every read, including overrides equal to defaults.
* Stage B keeps the computed, nonempty QVariantMap until an input changes.
  Returned copies share storage until written. Source and inherited palette
  refreshes, role, group and appearanceDefaults setters clear the map before
  notifying bindings. Appearance changes clear it before updating the QML
  palette, which can itself trigger synchronous reads.
* With appearanceDefaults enabled, each read checks the application palette
  cache key and resolve mask. This preserves Qt's notification paths without
  per-control application event filters. Instance ownership keeps overrides
  isolated across controls and engines without global keys or locking.

## Local measurements

On December 22, 2026, each configuration used a separate rebuild and staged
install with Qt 6.12.1, RelWithDebInfo, i9-14900HX, offscreen software at scale 1.
Follow the [profiling guide](../../performance.md) with two controls runs,
then appearance, memory and startup. Compare matching runs with
`task perf:compare`. Collect native and QML traces separately from timings.
The baseline is 2dfc9b8. Each controls run and appearance case has five
fresh processes, so nearest-rank p95 equals the maximum. Times are in ms.

| Metric, median / p95 and max | Baseline | A | A + B |
|---|---:|---:|---:|
| Create 100, run 1 | 45.40 / 49.80 | 39.30 / 41.17 | 31.27 / 36.07 |
| Create 100, run 2 | 43.21 / 44.54 | 39.62 / 46.76 | 31.67 / 32.73 |
| Create 1,000, run 1 | 245.57 / 248.11 | 211.09 / 213.22 | 132.73 / 136.40 |
| Create 1,000, run 2 | 248.00 / 253.15 | 211.48 / 213.84 | 133.03 / 133.33 |
| First frame 1,000, run 1 | 448.40 / 453.46 | 384.51 / 386.30 | 205.88 / 212.32 |
| First frame 1,000, run 2 | 454.08 / 460.57 | 388.11 / 391.67 | 205.16 / 213.61 |
| Private KiB 1,000, run 1 | 109296 / 109392 | 109348 / 109364 | 93036 / 93056 |
| Private KiB 1,000, run 2 | 109316 / 109356 | 109344 / 109384 | 93040 / 93064 |
| Changed appearance through swap | 94.83 / 97.96 | 97.22 / 98.22 | 95.04 / 102.64 |

Keep both stages. The map saves a further 37% of 1,000-button creation time
over A in both runs. Median private memory fell about 15% from baseline, well
inside the 5% growth limit. All changed reloads updated 100 bindings and
unchanged reloads emitted zero appearance, palette or shape signals.

Across 30 explicit Quick single-button startups, median / p95 / maximum
first frame was 45.02 / 59.65 / 63.83 ms, 47.14 / 58.26 / 59.18 ms and
45.85 / 58.79 / 60.60 ms respectively. Startup varied even without the
provider (Fusion without the platform theme rose 15% through first frame).
That path never loads this control. Single-process spikes across styles
and small changes in submillisecond phases limit startup conclusions.

Median private KiB retained between lifecycle cycles 5 and 25 was 24, 28,
20 for buttons and 56, 52, 64 for popups. One final-stage popup process
jumped at cycle 19 and ended up 788 KiB. Repeating the workload gave 48 KiB
median and 64 KiB maximum for popups and 28 KiB median for buttons. The
jump did not recur. These short runs show no new sustained growth pattern.

## Profile and acceptance

The 1,000-button native traces recorded 584, 491 and 302 performance-core
samples respectively at 997 Hz. Inclusive CPU attribution to
`ControlPalette::colors()` fell from 44.6% to 9.6% (including computation).
The initial 13.1% in `appearancePalette()` overlaps the baseline figure.
The intermediate library was replaced during staging, so its unresolved
symbols preclude a reliable per-function percentage. These short profiles
are directional. QML object finalization still accounts for about 20% of
final inclusive samples. All three 100-button QML traces counted 7,301
bindings, 1,908 creation events and 7,701 JavaScript events. Binding volume
and changed appearance propagation remain candidates for further profiling.

Regression coverage uses shared-map identity and caller detachment, synchronous
notification reads, independent engines, inherited and local role changes,
alpha and application overrides. Existing Quick palette and rendering tests
cover theme changes, equal-to-default disabled overrides, popups and Fusion.
