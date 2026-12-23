# Everyday desktop performance roadmap

**P0 is next.** Measure what HoloNight costs during ordinary desktop use
with appearance settings held constant. Use the results to confirm or
reorder P1–P6, then tackle one priority at a time.

| Priority | Area | Objective |
|---|---|---|
| P0 | Representative workloads | Establish the cost attributable to HoloNight |
| P1 | Application startup | Shorten the wait for a usable window |
| P2 | Control and icon creation | Make everyday interfaces cheaper to construct |
| P3 | Memory footprint | Reduce persistent overhead across applications |
| P4 | Interaction | Keep navigation, scrolling, resizing and animations smooth |
| P5 | Idle resources | Reduce background CPU use and wakeups |
| P6 | Object lifecycle | Prevent overhead from accumulating during long sessions |
| Deferred indefinitely | Live theme switching | Reconsider only after exhausting the priorities above |

## P0 — Representative workloads

Use this component's demo, controls gallery and installed packages. Cover
both Qt Widgets and Qt Quick. Repeat the same actions in the same executable
with comparable Qt configurations. Where supported, use Fusion with and
without the HoloNight platform theme to isolate platform costs, then compare
the HoloNight style. Record the actual plugins and styles loaded. See the
[profiling guide](performance.md#reading-results) for reference configurations
and the differences between benchmark fixtures and packaged applications.

| Scenario | What to measure |
|---|---|
| Launch each application and interact with its first window | Launch to first frame and first usable window, CPU time |
| Open and close windows, dialogs, menus and popups repeatedly | Opening latency, CPU time and resources retained after closing |
| Navigate pages, operate controls, scroll lists and resize windows | Frame times, missed frames and CPU use |
| Leave several applications open and idle together | CPU use, wakeups, private memory and proportional set size per process and in aggregate |

Record display backend, scale, refresh rate and launch conditions. Keep
raw evidence under ignored `build/perf/`. Report the observed differences,
variability and how often users encounter each cost before choosing the
next milestone.

## P1 — Application startup

Separate cold and warm launches. Trace platform theme initialization,
dependency loading, appearance configuration, palette setup, QML engine
and style initialization, then first window construction and presentation.
Keep [discovery optimization](sdd/platform-discovery-affinity/README.md)
suspended unless new evidence shows a meaningful recoverable cost.

## P2 — Control and icon creation

Measure standard Qt Quick Controls and shared HoloNight controls, including
repeated creation of menus, dialogs and delegates. Check unnecessary objects,
bindings and repeated calculations. Track initial icon request evaluations,
resolution, tinting and cache reuse separately from live theme changes.
Preserve the [ControlPalette optimization](sdd/control-palette-cache/README.md)
and skip the [rejected focus ring Loader experiment](sdd/button-focus-ring/README.md).

## P3 — Memory footprint

Separate fixed per-application costs and additional libraries from incremental
window and control allocations. Measure icon, palette and rendering caches.
Report private memory separately from shared library mappings and use
proportional set size to estimate the total across concurrent applications.

## P4 — Interaction

Check scrolling and delegate recycling, keyboard focus, hover, press and
selection feedback, popup transitions, resizing and layout recalculation.
Measure frame pacing and missed frames on Wayland. Revisit
[surface geometry](sdd/surface-resize/README.md) only if representative
workloads reveal a visible problem.

## P5 — Idle resources

The [initial audit](performance-audit.md) found little overhead in short
idle runs. Collect longer observations across several applications before
changing production code. Check the icon provider's 200 ms timer and other
periodic work, filesystem watchers, configuration monitoring, repaints and
binding evaluations. Measure CPU wakeups and assess potential battery impact.

## P6 — Object lifecycle

Repeat window and popup creation and destruction, page navigation and
delegate turnover over long sessions. Track memory growth, cache eviction,
objects, connections and resources after teardown. Distinguish genuine
leaks from bounded caching and allocator retention.

## Deferred indefinitely — Live theme switching

The [appearance study](sdd/appearance-profile/README.md) found 12 icon
request evaluations per button during a palette change. The avoidable cost
remains uncertain. Preserve the benchmarks and findings for future reference.

## How to evaluate each milestone

1. Identify a recurring workload users experience.
2. Measure a representative baseline with stable appearance settings.
3. Isolate HoloNight's contribution using matched comparisons.
4. Estimate how much of that cost can be recovered.
5. Implement the smallest change justified by the evidence.
6. Verify the improvement and check for regressions.
7. Document the outcome here, including rejected and deferred approaches.

Rank opportunities by frequency, measured impact, affected applications and
implementation risk. Use synthetic benchmarks to isolate an observed problem.
A synthetic result alone cannot justify production changes. Close an
investigation when the likely benefit is negligible or evidence is inconclusive.

Preserve appearance, behavior, accessibility and public APIs. Validate
relevant Widgets and Quick workloads, including fractional scaling. For
production changes, run focused regression tests, `task test` and local
`task check`. Keep this work inside `holonight-qt`. Start ecosystem-wide
measurements in a separate session at the umbrella root.
