# P1 — Application startup

## Decision contract

Improve launch through the first usable window while preserving visuals, behavior,
accessibility, configuration, automatic selection and public APIs. Measure installed
RelWithDebInfo executables. W1 starts immediately before process creation and ends
after a verified first tab (Widgets) or page (Quick) click and visual update.
The first paint callback and frame swap are proxies for presentation. Labwc
external mapping time is unavailable. Record CPU through W1 and sample private
memory and PSS after the existing 300 ms output settling interval, before shutdown.

Compare A (no platform theme, Fusion), B (HoloNight platform, Fusion) and C
(HoloNight platform and explicit style). Both Quick apps import shared HoloNight
controls even in A. B−A estimates integration, C−B includes differences in style
and rendered content, and C−A combines them. None alone establishes recoverable
cost. P0 and P3 used different hardware and cannot supply the acceptance baseline.

Use two passes of 20 complete rounds, rotating A/B/C and reversing the order
in pass two. Each launch gets a fresh process. Cold means a new private cache
tree. Warm reuses one primed tree per pass, build, application and case.
Index −1 records the excluded prime. Leave system and filesystem caches alone.
Separate plain calibration, instrumented preflight and diagnostics from measurements.
Reject incomplete or incompatible runs. Keep all raw data under ignored build/perf.

Before changing production, select one application/cache target from diagnostics,
preserve the staged baseline and compare identical installations for noise.
Pair C builds in alternating order reversed in pass two. Require at least 5%
median usable improvement in each pass, exceeding same-build noise, with both
paired 95% intervals excluding zero. Use 5,000 fixed-seed bootstrap draws of
paired round differences. Reject repeated usable regressions over 5% elsewhere.
Investigate repeated regressions over 10% in first visual update, interaction,
p95, CPU or memory. CPU savings alone cannot qualify.

## Labwc baseline

On 25 December 2026 the host used an i9-9900K (CPUs 0–15, powersave,
balance_performance), NVIDIA GTX 1660 SUPER 620.85.02, Labwc
0.20.3-11-g1aaaef12, Qt 6.12.1 and DP-1 at 3840×2160, 59.997 Hz and
1.25 DPR. Quick reported NVIDIA OpenGL, Widgets raster. The staged build
used -O2 -g -DNDEBUG. Reference run `startup-20261225-103851-831852` at
`2e7a661` completed 720 timed launches and 18 primes. Earlier smoke runs
overlapped tests adding plugins to the prefix and failed inventory validation.
Both isolated smokes passed.

Each entry gives pass one / pass two in ms. C is median usable latency.
Differences are medians of within-round differences.

| Workload | C | B−A | C−B | C−A |
|---|---:|---:|---:|---:|
| Widgets cold | 49.2 / 48.3 | 3.3 / 2.5 | 0.9 / −0.5 | 4.1 / 0.6 |
| Widgets warm | 50.5 / 50.8 | 6.2 / 3.8 | −1.2 / 3.1 | 3.1 / 6.3 |
| Quick cold | 396.9 / 400.5 | −1.7 / −2.8 | 49.1 / 49.2 | 48.6 / 52.2 |
| Quick warm | 320.2 / 330.7 | −5.4 / −7.8 | 17.8 / 25.9 | 18.2 / 22.5 |
| Gallery cold | 625.7 / 618.1 | −38.2 / −36.9 | 41.7 / 30.3 | 5.9 / −4.6 |
| Gallery warm | 555.1 / 559.6 | −40.0 / −42.4 | 39.6 / 37.1 | −2.4 / −1.7 |

Select **warm Widgets** for the split dependency diagnostic. Both B−A
intervals exclude zero (0.3–16.6 and 2.0–6.5 ms). This is the only app
where enabling the platform brings in Qt Quick and Quick Controls. Test
the existing explicit-style fast path before considering any production work.

## Attribution and limits

The native diagnostic `startup-20261225-104817-341436` traced all nine
combinations. The Quick processes used private NVIDIA GLCache and Qt
pipeline paths. No traced application cache escaped the private trees.
QML import logs and the file trace cover imports and style selection.
Monotonic markers span generic plugin creation, window show, event loop,
first visual callback and interaction. Loader statistics and strace include
instrumentation overhead. Do not subtract those durations from W1.

Ranked by the evidence for recoverable time and implementation risk:

1. **Widgets dependency loading.** A avoids the Quick libraries. B and C
   load them through the platform plugin even with an explicit Quick
   style. The existing [split experiment](../platform-split/README.md)
   can isolate the benefit here. Generalizing its explicit path requires
   protecting implicit selection, application configuration and late Quick
   loads. A full plugin split adds packaging and delegation risks.
2. **Quick control and icon creation.** The cold Quick C−B intervals were
   32.5–65.6 and 21.7–62.9 ms. Warm costs were lower. Gallery C−B was
   positive too, but its C−A intervals included zero throughout. These
   styles construct and draw different controls. Removing the difference
   wholesale would violate appearance requirements.
   In offscreen Quick Callgrind run `startup-20261225-104810-912959`,
   inclusive instructions under QQmlApplicationEngine::loadFromModule
   were 391 / 361 / 452 million for A/B/C. C spent about 68 million
   instructions in HnIconPalette::colors(), including repeated theme
   resolution and palette construction. These counts overlap. They cover
   software rendering with teardown, and Valgrind reported a brk segment
   warning in all three cases. Use this as a P2 investigation lead only.
3. **Quick platform discovery.** Quick B−A showed no repeatable penalty.
   Explicit styles bypass the temporary discovery engine. Replacing its
   import resolution cannot explain the C−B cost. Keep this work suspended.

## Matched experiments

Two independent installs from the same build
(`startup-20261225-104907-070961`) produced 480 measured launches.
All 12 usable intervals included zero. The largest absolute paired median
difference was 3.3% for warm Widgets. The target's pass differences were
+1.5 and −0.8 ms (+3.3% and −1.7%). Wide intervals, especially the first
pass's −3.0 to +22.7 ms, limit precision.

The isolated Widgets trial (`startup-20261225-105535-155015`, 160 timed
launches) replaced only the staged platform plugin with the benchmark
split plugin. Median paired warm usable latency fell 10.5 and 12.9 ms
(19.5% and 24.7%), with candidate−baseline intervals of −41.1 to −7.0
and −20.6 to −10.0 ms. The first paint accounted for nearly all the gain.
Cold improvements were 13.0% and 14.6%. The standalone split layout cannot
delegate and is unsuitable for Quick. The full trial stages both plugins
in both installations and selects the split search path only for the candidate.

## Decision

**Reject the split. Keep production unchanged.** The three-app comparison
(`startup-20261225-105831-765175`, 480 timed launches) failed two gates.

* Warm Widgets improved by 18.3% and 20.7% in paired medians, but the
  95% intervals were −12.6 to −6.0 and **−40.9 to +5.0 ms**. The second
  includes zero. Cold Widgets improved by 16.9% and 16.5%. Do not switch
  the selected target after seeing the results.
* A separate late-load test launches with QT_QUICK_CONTROLS_STYLE set to
  Holonight, clears it after QGuiApplication construction and only then
  loads Quick. Production has already resolved the style. The split skips
  that initialization. The Button and TextField come from Fusion instead
  of HoloNight. Caching a private copy of the setting would not make Qt
  read it later. Forcing an application resource or changing the process
  environment would change the application's configuration semantics.

Quick cold and warm usable differences were +0.2% / −3.7% and −1.0% /
−0.7%. Gallery cold and warm differences were +0.6% / −1.0% and +0.3% /
+1.4%. No other workload repeatedly regressed by over 5%. First visual
latency, interaction, usable p95, CPU, private memory and PSS showed no
repeated regression above 10%. Warm Widgets CPU fell about 20% in both
passes, insufficient to override either failed gate.

Next, investigate control and icon construction in P2. Keep the split
benchmark-only. See the [profiling guide](../../performance.md#installed-application-startup)
for build, smoke, diagnostics, matched comparison and replay commands.
