# Does CPU placement explain discovery benchmark variability?

The [matched study](../platform-discovery-matched/README.md) found large
construction differences between identical production plugins. This
experiment tests whether restricting startup to performance cores makes
the measurements reliable enough for a full validation run. The baseline
is `a83e051`. All changes are confined to benchmark tooling and documentation.

## Reproduction

Use an idle Linux Wayland desktop with hybrid CPU masks in sysfs, Qt from
`qmake6`, util-linux `taskset` and `setpriv` with seccomp support, libseccomp
and Python with NumPy. Run sequentially from the component root. Keep
builds, tests and profilers out of the measurement window.

```sh
task perf:build
python3 -m unittest discover -s benchmarks
task perf:platform-discovery-affinity -- --smoke
task perf:platform-discovery-affinity
task perf:platform-discovery-affinity -- --historical build/perf/matched-20261223-150619-130469
```

Each invocation writes a new directory under `build/perf`. Use
`--report build/perf/affinity-…` to regenerate a full run's Markdown and
JSON reports. Historical analysis reads the original samples and writes
elsewhere. Smoke runs exercise both backends without estimating effects.

## Method

The driver reuses the matched plugin inventory, RUNPATH, dependency,
decision, mapping and appearance checks. Each pass stages two production
copies A and B and the engine-free trial. The environment cases are Fusion
late Quick, Widgets and GUI, plus automatic Quick. The private default
installation cases are automatic late Quick and hybrid.

Both scheduling modes run consecutively for each case. The first mode
alternates each round and reverses between passes. Cases rotate by one
position per round. Both modes see the same variant order within a round.
Each case occupies every position five times and uses all six permutations
five times. Position and permutation are consequently related. Position
summaries describe the observations and cannot isolate an order effect.

The unrestricted probe inherits the desktop mask. For the other mode
`taskset` applies the intersection of `/sys/devices/cpu_core/cpus` and
the parent's permitted CPUs before exec. A preliminary Wayland smoke
test found Mesa disk and shader workers restoring the entire CPU mask.
The pinned probe therefore uses `setpriv` with a libseccomp filter that
returns EPERM for subsequent `sched_setaffinity` calls. This also sets
no-new-privileges. The extra launch work precedes the application timer,
but worker responses to denied resets may affect timings. The driver and
compositor keep their original affinity. No governor, scheduler policy
or system power setting changes. The driver checks the main thread and
all surviving workers while the process waits after publishing results.

For each backend and pass, `samples.jsonl` contains one initial observation
per combination (round −1) and 30 measured rounds. The initial observation
need not be cold. The six rounds in `diagnostics.jsonl` use separate
processes to sample the constructing thread's CPU, CPU time, scheduling
policy and context switches around application creation. Boundary CPUs
cannot detect migrations away and back. These processes never contribute
to the primary timing summaries.

Each pass JSON reports initial values, repeat medians, nearest-rank p95,
maxima and population standard deviations, including deferred loading,
memory and watches. Differences subtract within rounds. Percentages divide
by the reference in that round and are omitted for zero denominators.
For construction and cumulative first frame the 95% percentile intervals
use 10,000 draws of complete triples with replacement (NumPy seed
20261223). This preserves within-round pairing but assumes rounds are
exchangeable. Neither intervals nor paired percentages decide acceptance.

The primary change is 100 × (median candidate − median reference) /
median reference. A control fails if B versus A exceeds 10% in the same
direction twice. Require lower median absolute construction change and
fewer individual construction crossings per backend across both passes.
Check cumulative frame controls separately. Automatic Quick and hybrid
must improve by at least 10% against each copy on every pass. Repeated
slowdowns above 10% against either copy fail Fusion construction or any
cumulative frame comparison. The historical study retains its original
29 repeats after excluding round zero.

## Results on 23 December 2026

**Suspend production adoption.** Both modes passed the targeted gain,
repeated control and regression checks. Neither backend met both
reliability requirements. Affinity reduced the timing spread but did
not consistently improve agreement between identical binaries. The data
do not justify a full-matrix validation milestone.

The full run is in `build/perf/affinity-20261223-165213-894576` with
4,320 timed processes, 144 initial observations and 864 diagnostics.
The Intel Core i9-14900HX permitted CPUs 0–31, with 0–15 in the performance
mask and the powersave governor. Qt 6.12.1 ran from a RelWithDebInfo build.
Offscreen software reported 60 Hz and scale 1. Wayland reported graphics
API 3 on a 2560 × 1600 display at 240 Hz, compositor scale 1.25 and device
pixel ratio 2. One-minute load ranged from 1.22 to 2.21 offscreen and
1.76 to 2.72 on Wayland. All 64 matched differential scenarios passed.
Direct dependencies and live mappings passed validation and all 4,464
primary and initial observations had one appearance watch.

### Control agreement

Each entry gives the median absolute B versus A percentage change and
the number of changes over 10% across two passes. Each mode has 12
construction comparisons and eight cumulative frame comparisons.

| Backend | Placement | Construction | Paired construction | First frame |
|---|---|---:|---:|---:|
| Offscreen | Unrestricted | 3.59%, 0 | 1.38%, 0 | 3.18%, 0 |
| Offscreen | Performance | 1.04%, 0 | 0.97%, 0 | 0.54%, 0 |
| Wayland | Unrestricted | 2.51%, 1 | 1.36%, 1 | 2.03%, 0 |
| Wayland | Performance | 2.88%, 0 | 1.26%, 1 | 0.94%, 0 |

Offscreen started with zero crossings, leaving no room for a reduction.
Wayland eliminated one crossing while its typical discrepancy increased.
In unrestricted Wayland pass two, late Fusion B was 18.0% faster than A
(95% interval −27.4% to +15.3%). The paired median was −0.34%
(−10.3% to +6.6%). Conversely, on performance cores in Wayland pass one,
automatic Quick B was 9.33% slower (+1.30% to +20.36%) with a paired
median of +11.85% (+2.04% to +17.07%). The independent estimate fell
to +3.1% in pass two. Pairing can change which cases cross the threshold.

Reanalysis in `build/perf/affinity-20261223-165832-276634` reproduced
41/180 construction crossings and 16/180 paired crossings across all
30 historical cases. Offscreen contributed 13 and 5, the first Wayland
pair 16 and 6, and the second pair 12 and 5. One historical independent
frame control crossed out of 108. The smaller current matrix and changed
desktop conditions preclude attributing the drop from historical counts
to affinity alone.

### Construction distribution and scheduling

Across the 36 case, variant and pass combinations per backend, the median
change from unrestricted to performance cores was −9.1% offscreen and
−12.5% on Wayland for construction medians, −23.7% and −19.6% for p95,
and −44.7% and −29.2% for population standard deviation. Grouping by
case position and pooling variants, the median changes over cases and
passes were negative in all six positions, ranging from −8.2% to −6.4%
offscreen and −18.3% to −9.1% on Wayland.

Each cell below summarizes 216 separate probes. CPU time is the mean
for the constructing thread. Switch counts are totals.

| Backend | Placement | Performance CPU at start / end | Different boundary CPUs | Thread ms | Voluntary / involuntary switches |
|---|---|---:|---:|---:|---:|
| Offscreen | Unrestricted | 181 / 211 | 62 | 6.93 | 0 / 152 |
| Offscreen | Performance | 216 / 216 | 25 | 5.78 | 0 / 78 |
| Wayland | Unrestricted | 213 / 214 | 117 | 8.16 | 1104 / 131 |
| Wayland | Performance | 216 / 216 | 109 | 7.33 | 1095 / 129 |

Unrestricted Wayland already used performance cores at nearly every
boundary. Frequent CPU changes and voluntary switches persisted with
affinity. Scheduling is a plausible contributor to offscreen dispersion.
The diagnostic processes cannot identify where a specific slow primary
observation ran or explain the remaining Wayland variation.

### Trial versus production

Ranges cover both references and both passes. Positive gains mean shorter
construction. The last column is the largest cumulative frame slowdown.

| Backend | Placement | Quick gain | Hybrid gain | Worst frame |
|---|---|---:|---:|---:|
| Offscreen | Unrestricted | 41.9–44.8% | 37.6–41.5% | 5.0% |
| Offscreen | Performance | 44.1–45.1% | 39.4–40.5% | 1.1% |
| Wayland | Unrestricted | 24.9–31.2% | 21.3–28.4% | 3.7% |
| Wayland | Performance | 20.2–27.0% | 19.8–31.9% | 3.9% |

Individual Fusion slowdowns remain. On performance cores in Wayland
pass two, late Quick slowed 12.0% against A and 12.6% against B after
improving in pass one. GUI slowed 9.8% then 15.1% against A. Only the
second value exceeds the threshold. The unchanged repeatability rule
therefore passes while leaving uncertainty about explicit overrides.
