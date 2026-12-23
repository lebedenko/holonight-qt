# HoloNight Qt performance audit, December 2026

These are exploratory local baselines at a381537 with the profiling changes in
the working tree. No runtime optimization has been applied. See the
[reproduction guide](performance.md) for fixtures and measurement boundaries.
See the [ControlPalette follow-up](sdd/control-palette-cache/README.md) for the measured optimization.
See the [Button focus ring study](sdd/button-focus-ring/README.md) for creation and keyboard traversal measurements.
See the [surface resize study](sdd/surface-resize/README.md) for fixed-window geometry and rendering measurements.

Qt 6.12.1, RelWithDebInfo, Intel Core i9-14900HX. Startup, creation, resolver,
lifecycle and appearance measurements used offscreen software at scale 1.
Desktop idle and rendering used Wayland, scale 2, 240 Hz, OpenGL on Mesa
Intel RPL-S. The compositor tiled windows and sometimes overrode requested
sizes. Some measurements overlapped local acceptance work, including desktop
rendering during static analysis. Treat absolute times and tails as provisional.
Recheck on a quiet machine before setting budgets or shipping changes.

## Ranked findings

Rank combines measured median overhead, recurrence and likely reach of the
shared code. No cross-application usage data was collected.

1. **Confirmed — standard button creation.** In five fresh processes per case,
   100 buttons took 41.79 ms with Holonight versus 25.44 ms with Fusion.
   At 1,000 the gap grew to 246.08 versus 62.04 ms. A second run returned
   240.86 versus 58.51 ms. Separate QML traces of 100 buttons counted 7,301
   versus 2,903 Binding events, 1,908 versus 1,307 Creating events and 7,701
   versus 3,503 JavaScript events. These support investigating object and
   binding volume. Individual binding costs remain unresolved. Dense forms
   and eagerly populated views pay this on each creation. Profile repeated
   style subtrees and defer unused children where possible. Check keyboard
   focus, implicit sizing and palette updates. Repeat both sizes with
   `task perf:controls` and the paired QML traces.
2. **Confirmed — repeated surface geometry.** Creating 100 HnSurfaceFrames
   took 6.22 ms versus 0.51 ms for rectangles. In 600 desktop resize steps
   per case, median time through swap was 20.96 versus 8.43 ms and p95 was
   50.87 versus 16.89 ms. Median frame-scene changes were 24,200 including
   width and resolved shape versus 12,100 width changes. This affects every
   resize of a dense surface grid. Rectangles lack semantic paths, so the
   recoverable fraction is unknown. Test reusing geometry for identical
   inputs and check fractional scaling, corners, borders and clipping.
   Repeat `task perf:rendering -- --desktop` with scene graph timing.
3. **Confirmed — platform integration and discovery.** GUI construction
   rose from 0.71 ms without the platform theme to 6.97 ms with it and Fusion.
   The mapped Qt library count rose from 3 to 13, including Quick and QML.
   Widgets rose from 0.73 to 6.95 ms. The part caused solely by dynamic
   linking is inconclusive. With identical Holonight style selection, automatic
   versus explicit GUI startup took 8.19 versus 7.00 ms and 4,104 versus
   3,612 KiB private memory. The file trace counted 642 versus 469 operations.
   Callgrind attributed 7.97 million inclusive instructions to automatic
   selectQuickControlsStyle versus 56 thousand explicit, including 6.75
   million in QQmlEngine construction on the automatic path. Quick application
   construction was 2.94 versus 1.61 ms, first swap 42.16 versus 41.12 ms.
   This fixed cost reaches even non-Quick clients. Investigate deferring
   discovery or obtaining import roots without a temporary engine. Preserve
   explicit overrides and installation precedence. Recheck all four binaries
   with `task perf:startup -- --trace` and both GUI Callgrind runs.
   The [follow-up study](sdd/platform-startup/README.md) isolates dependency
   loading and temporary engine creation across all four executables.
   The [split prototype](sdd/platform-split/README.md) also tests late loading.
   The [engine-free study](sdd/platform-discovery/README.md) compares automatic
   discovery through environment and installation paths.
   The [matched-layout follow-up](sdd/platform-discovery-matched/README.md)
   tests the three explicit overrides with identical plugin search layouts.
   The [CPU affinity study](sdd/platform-discovery-affinity/README.md) checks
   whether performance cores stabilize the production controls.
4. **Confirmed — populated appearance propagation.** Changing both scheme
   and shape scale took 75.77 ms synchronously versus 0.16 ms unchanged.
   Through the next swap this became 93.06 versus 0.20 ms. One reader and
   one file watch served the scene. Each effective signal fired once and 100
   palette bindings changed. Unchanged reload emitted zero. Live theme
   switches are infrequent but can stall the GUI. The [live appearance study](sdd/appearance-profile/README.md)
   isolates the dominant cost to palette changes in icon buttons and records
   12 request evaluations per button. Use `task perf:appearance-profile`
   for the matrix and `task perf:appearance` for the historical comparison.

## Other hypotheses

* **Unsupported sustained idle churn.** Across five 30-second windows each,
  median CPU was 0.011% empty, 0.013% gallery and 0.027% shared. All median
  swap counts were zero. No appearance notifications occurred. Up to two
  swaps occurred on the populated scenes. Their cause is inconclusive.
  Separate desktop traces counted zero file operations during each 30-second
  observation window. Kernel wakeup tracing was unavailable. Dispatcher
  signals and scheduler timeslices are proxies.
* **Unsupported warm resolver rescans.** One cold request took 1.423 ms.
  The 128-request warm batch took 0.485 ms with 128 hits, zero scans and
  zero artwork reads. Additions forced four directory scans on first replay
  and none on second replay. Deferred versus synchronous completion for
  100 identical SVG buttons took 77.72 versus 72.20 ms. Benefits for mixed
  uncached artwork are inconclusive. IconButton creation took 35.75 versus
  26.17 ms for ToolButton with different state and tint behavior. Attribution
  to icon loading alone is inconclusive.
* **Unsupported persistent list slowdown.** Median desktop scroll intervals
  were 4.29 ms for HnListDelegate and 4.30 ms for ItemDelegate. Both destroyed
  a median 53 delegates. p95 was 10.19 and 10.81 ms. Standard button resize
  reached 8.74 ms median and 19.94 ms p95. Compositor and scheduling effects
  make missed-frame attribution inconclusive.
* **Inconclusive lifecycle growth.** Median private growth between cycles 5
  and 25 was 36 KiB for 100 buttons and 56 KiB for popup windows. The popup
  retained two additional QObject descendants after 60 pairs versus zero
  under Fusion. Median synchronous open/close was 170 versus 36 microseconds.
  Massif showed a fluctuating heap and a drop at teardown. These data cannot
  distinguish allocator caches from leaks. Extend the lifecycle series before
  changing ownership.
* **Inconclusive packaged startup.** The empty Quick window reached its first
  swap in 8.67 ms versus 260.60 ms for the gallery source fixture. Content,
  imports and compilation differ. This gap cannot be assigned to one control
  or extrapolated to the installed gallery executable.

## Local evidence

Run directories under `build/perf/` retain samples and generated Markdown.
The IDs below share the date prefix `20261221-`. They are local evidence,
excluded from source control.

| Evidence | Run suffix |
|---|---|
| Startup and separate smoke syscall diagnostics | 235534-286305, 235506-008701 |
| Desktop idle and rendering | 234724-978577, 235803-554208 |
| Controls and independent comparison | 235605-757847, 235632-351610 |
| Memory, icons and appearance | 235620-652653, 235032-241671, 235628-865599 |
| Callgrind auto and explicit | 235226-761708, 235240-514004 |
| Native perf and popup Massif | 235711-655847, 235841-827067 |
| QML Holonight and Fusion | 235824-352876, 235825-035914 |
| Scene graph timing and overdraw run | 235825-465564, 235754-092086 |
