# Everyday desktop performance baseline

## Question and scope

Which recurring costs can the Qt provider address with the widest benefit?
P0 measures installed examples with a fixed appearance. It changes no application,
shipped plugin, public API or style. Findings apply to these workflows on one
machine. They cannot predict daily usage or costs in other components.

## Reproduction

From the component root, use Linux procfs, Qt Test, Qt OpenGL, Python with NumPy
and a quiet hardware-accelerated Wayland session. On Hyprland the driver uses
`hyprctl` to observe mapping. Leave the same output focused, keep the pointer
still and leave power settings and CPU affinity unchanged.

```sh
task perf:build
python3 -m unittest discover -s benchmarks
task perf:desktop -- --smoke
task perf:desktop -- --smoke --scale 1.25
task test
task check
# Wait for builds and checks to finish before collecting.
task perf:desktop
task perf:desktop -- --report build/perf/desktop-<run-id>
```

Repeat `--scenario W3 --scenario W4` to select workloads. The driver prints an
ignored run directory containing metadata, the planned schedule, raw JSON lines,
diagnostics, and derived JSON and Markdown reports. Smoke uses one round per
configuration and makes no priority comparisons. The scale option is a software
offscreen smoke check. A failed run keeps its evidence. Start a fresh collection
after resolving the cause. Never splice rounds from different runs.

## Contract

The profile preset builds RelWithDebInfo. The staged binaries are
`holonight_widgets_demo`, `holonight_demo` and `holonight_controls_gallery`.
Only instrumented processes receive a generic plugin from the profile build.
Separate Widgets and Quick modules keep Quick out of the Widgets probe.
Each configuration has a read-only Dark appearance file with shape scale 1.0.

| Case | Platform theme | Standard style |
|---|---|---|
| A | HoloNight disabled | Fusion |
| B | HoloNight | Fusion |
| C | HoloNight | HoloNight |

B−A estimates platform integration, C−B the additional standard style cost
with that platform, and C−A their joint effect. Both Quick programs retain
Core, Controls and associated dependencies throughout. Their A case cannot
isolate the total cost of shared controls. The system config library is an
external dependency. Mapped provider libraries must come from the stage.

| Workload | Independent rounds per case, application and pass | Verified work in each round |
|---|---:|---|
| W1 | 20 | Fresh launch through the first tab or gallery page change, plus a separate launch without the probe |
| W2 | 5 | 25 cycles of Widgets menu and modal message box, Quick secondary window and popup, or gallery command palette |
| W3 | 5 | 10 tours of all five tabs or six gallery pages, returning to the start |
| W4 | 5 | 10 sequences of available checkbox or switch, text edit, keyboard focus and combo selection operations |
| W5 | 5 | 120 scroll steps in both directions on the Widgets list and table, Quick list or gallery Inputs page |
| W6 | 5 | 120 alternating grow and restore requests, verifying logical sizes |
| W7 | 3 groups | Three uninstrumented processes together, 10 seconds settling then 60 seconds idle |
| W8 | 3 | 50 navigation and lifecycle cycles, sampling before and after cycles 5, 25 and 50 |

The probes use existing controls, semantic properties and Qt Test input.
Scroll positions are driven directly. W5 excludes setup navigation. W6 tries a
short geometry check first. If tiling blocks it, the driver starts a private
floating Sway session and labels those results separately. Geometry checks
cover Qt window sizes. They cannot confirm physical presentation.

Launch starts at the parent's monotonic timestamp before process creation.
Widgets records the event-loop callback following a main-window paint.
Quick timestamps frameSwapped on the rendering thread. Usability also requires
the input state change and a subsequent update. The output assignment is
sampled again after startup timing ends because Wayland can assign the screen
late. Hyprland mapping deltas estimate probe overhead at a common external
endpoint. Polling resolution and compositor scheduling limit that estimate.
Popup opening uses exposed or opened state. Modal dialog timing includes dismissal.
Control selection in Quick ends at the verified index change.

Process CPU covers all threads. Idle percentages use one core as 100%.
Private KiB sums Private_Clean and Private_Dirty. PSS comes from smaps_rollup.
Sum PSS across processes to account for sharing. Scheduler timeslices for surviving
threads and instrumented dispatcher awake signals are proxies only. Direct
wakeups require kernel counters and stable thread membership. Retention samples
allow 250 ms and deferred deletion before counting main-root descendants,
windows, threads and descriptors. Caches, probe records and allocator pools
can grow without a leak.

The two passes reverse order and rotate ABC within rounds. One initial warm-up
per application and case per pass is recorded separately and excluded.
No caches are flushed. Each process contributes one observation per metric.
Per-action medians and p95s summarize repeated actions within each process.
The report gives median, nearest-rank p95, maximum and population SD across
processes. Paired differences use the same round. Their percentile intervals
resample entire paired rounds 5,000 times with a fixed seed. Relative changes
use paired denominators where nonzero. Three or five rounds give coarse
intervals. Continuous W5 and W6 count intervals longer than one and two refresh
periods plus 1 ms. Swap and paint intervals include scheduling effects.

## Findings and decision

**Investigate P3 memory footprint next.** Private and proportional memory
increased across the three programs in both passes. The difference persists
while the programs sit idle. Timing effects were narrower or less consistent.
Keep the other milestone IDs and their relative order. The measurements
support investigation, with no demonstrated recoverable fraction yet.

Local run `desktop-20261224-020636-821180` at `4ff3555` recorded 900
scheduled observations including 18 excluded warm-ups. The diagnostic log
also contains two resize preflights. All 882 measured observations passed
validation without retries. Regenerating both reports produced identical
files. The host ran Qt 6.12.1 on Hyprland with an i9-14900HX, inherited CPUs
0–31 and the powersave governor. Quick used Mesa Intel Graphics (RPL-S).
The settled output was DP-3 at 59.997 Hz and DPR 1.5. Native resize worked.
Software DPR 1.25 was checked separately.

### Persistent footprint

Paired median differences in KiB per concurrent group follow. Brackets show
95% bootstrap intervals. Medians of the two component differences need not
sum to the median of the total.

| Metric | Pass | B−A | C−B | C−A | Paired change |
|---|---:|---:|---:|---:|---:|
| Private | 1 | +5,116 | +11,260 | +14,780 [12,452, 16,376] | +8.4% |
| Private | 2 | +4,776 | +13,196 | +19,500 [13,988, 20,344] | +11.1% |
| PSS | 1 | +6,429 | +11,913 | +16,662 [14,522, 18,342] | +6.3% |
| PSS | 2 | +5,168 | +13,993 | +21,566 [16,059, 22,359] | +8.1% |

C−A private increases per open application were 6,920 and 6,964 KiB for
Widgets (+27.3%, +27.5%), 5,680 and 7,676 for Quick (+9.9%, +13.4%) and
3,656 and 3,436 for the gallery (+3.9%, +3.7%). The largest aggregate step
was C−B. Widgets alone gained about 11–12 MiB with the platform and gave
back about 5 MiB with the style. Shared mappings can change private accounting
between programs. Use both group totals before attributing bytes to a library.
The [prior discovery investigation](../platform-discovery-affinity/README.md)
does not establish a recoverable amount here. Confidence is moderate given
three groups per pass. Changing load order or cache lifetime risks breaking
style discovery and shifting costs into interactions.

### Other candidates

All paired figures below give pass 1 then pass 2. They describe measured
workflows without assuming a daily frequency.

| Candidate and recurrence | C−A evidence | Interpretation and risk |
|---|---|---|
| P1, once per fresh launch | Usable Widgets +5.24/+3.92 ms (+4.7/+3.0%), Quick −0.57/+31.99 ms (−0.1/+8.0%), gallery −12.15/−55.43 ms (−2.3/−9.2%). Quick CPU +17.47/+18.81 ms (+7.7/+8.0%). | CPU evidence is stronger than latency. Every usable interval includes zero. Low confidence in user-visible savings. Preserve automatic style selection and keep discovery work suspended. |
| P2, one secondary window per Quick lifecycle cycle | Opening +23.57/+16.26 ms (+42.1/+18.8%). C−B +22.97/+6.28 ms. Both total intervals include zero. Gallery palette −0.27/−1.38 ms (−1.3/−6.1%). | Low confidence. Window creation includes compositor work. No separate per-icon estimate. Preserve the [palette cache](../control-palette-cache/README.md) and avoid repeating the [focus ring experiment](../button-focus-ring/README.md). Deferral risks first-use latency. |
| P4, one modal dialog per Widgets cycle | +3.51/+2.49 ms (+19.4/+14.4%), intervals [3.18, 6.03] and [1.51, 3.08] ms. B−A +1.72/+1.16 ms and C−B +1.79/+0.48 ms. | Moderate confidence in a small combined cost, limited reach. Includes dismissal. Changing popup behavior risks focus and grab regressions. |
| P5, three idle applications per hour | CPU +0.05/−0.22 seconds (+1.2/−4.9%). Production medians 4.44/4.29 CPU seconds per hour. Scheduler timeslices −0.03/+0.07 per second. | No stable penalty relative to the [earlier audit](../../performance-audit.md). Direct wakeup counters unavailable. Low confidence in savings. Changing watchers or timers risks stale state. |
| P6, 50 navigation and lifecycle cycles | Quick private growth above A was +3,212/+6,048 KiB (+25.9/+66.2%). Gallery +708/+720 KiB (+22.0/+20.7%). | Moderate confidence in additional retained bytes, low confidence in progressive leakage. Premature cache eviction risks recreation costs. |

W3 navigation averaged five actions per tour or six in the gallery.
Widgets improved by 0.24/0.64 ms per action (5.6/14.4%). Quick changed
by +0.66/−0.51 ms (+1.4/−1.0%) and the gallery by +0.19/+0.42 ms
(+0.7/+1.6%). W4 Quick controls changed by +0.97/+0.20 ms (+4.7/+0.9%)
per action over seven actions. W5 Quick scrolling changed by −0.84/−0.36 ms
(−3.4/−1.5%) and W6 resizing by +1.06/+0.69 ms (+2.2/+1.4%) per step.
More than 90% of Quick scroll and resize intervals exceeded one period
even under A. Gallery resize intervals over two periods rose 3.75 percentage
points in pass 1 and fell 0.42 in pass 2. The workload waits for updates
between steps. This pacing cannot be assigned solely to the style or used
as a physical dropped-frame count. Keep the [surface study](../surface-resize/README.md)
as context.

### Retention and uncertainty

Median production private growth in KiB relative to cycle zero follows.

| Application | Pass | Cycle 5 | Cycle 25 | Cycle 50 |
|---|---:|---:|---:|---:|
| Widgets | 1 | 1,708 | 2,404 | 3,348 |
| Widgets | 2 | 2,144 | 2,868 | 7,888 |
| Quick | 1 | 10,868 | 14,780 | 14,936 |
| Quick | 2 | 7,960 | 14,748 | 15,180 |
| Gallery | 1 | 2,904 | 4,056 | 3,928 |
| Gallery | 2 | 3,328 | 4,484 | 4,356 |

Widgets had three extra descendants and one additional window by cycle 5
in both passes. Quick had no additional descendants and the gallery had
62, versus one under Fusion. These counts remained flat through cycle 50.
Production thread and descriptor median changes at cycle 50 were zero.
Widgets private growth was noisy, including one pass 2 process rising
from 776 to 7,888 KiB between cycles 25 and 50. Its cause is unresolved.
Quick growth slowed after cycle 25. Keep these observations in the sample.

Wayland initially reported eDP-1 at DPR 2 for 375 of 378 W1 launches,
including warm-ups. Three production Quick launches already reported DP-3.
Excluding their complete matched rounds as a sensitivity check gives
+5.85 ms [−33.94, 62.51] and +33.29 ms [−25.24, 71.53] for Quick
usability. The conclusion is unchanged. The production Quick mapping
delta with instrumentation moved from −5.28 to +27.32 ms. No constant
correction is justified. The slowest measured usable launches were gallery
Fusion A at 676 and 674 ms. Their cause cannot be isolated from these data.

Earlier incomplete collections were discarded after menu exposure failures.
The final Widgets probe opens the existing File menu at its action geometry,
allows 150 ms after Wayland transitions and verifies parent activation before
timing. This wait contributes to whole-cycle elapsed time. Full collection
logs any failed interaction and permits one fresh process for that slot.
Smoke fails immediately. No timing threshold selects successful observations.
