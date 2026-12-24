# Everyday desktop performance roadmap

**P3 memory footprint is next.** The [P0 desktop baseline](sdd/desktop-performance-baseline/README.md)
found an additional 14.4 and 19.0 MiB of private memory across three idle
applications in two passes. PSS rose 16.3 and 21.1 MiB. Every application
contributed. Launch and interaction latency did not show a similarly broad,
repeatable regression. Keep milestone IDs stable and investigate one area at a time.

| Order | Area | Objective |
|---|---|---|
| P0 complete | Representative workloads | Establish the cost attributable to HoloNight |
| P3 next | Memory footprint | Reduce persistent overhead across applications |
| P1 | Application startup | Shorten the wait for a usable window |
| P2 | Control and icon creation | Make everyday interfaces cheaper to construct |
| P4 | Interaction | Keep navigation, scrolling, resizing and animations smooth |
| P5 | Idle resources | Reduce background CPU use and wakeups |
| P6 | Object lifecycle | Prevent overhead from accumulating during long sessions |
| Deferred indefinitely | Live theme switching | Reconsider only after exhausting the priorities above |

## P0 — Representative workloads

The [measurement contract and findings](sdd/desktop-performance-baseline/README.md)
cover the installed Widgets demo, Quick demo and gallery under Fusion with
and without platform integration and under production HoloNight. The
[profiling guide](performance.md#everyday-desktop-workloads) explains reproduction.
Keep appearance fixed. Live switching remains deferred.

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

Start with the persistent W7 platform and style differences. Confirm any
reduction with both private memory and aggregate PSS and check W1 and W4
for shifted costs. Separate fixed per-application costs and additional libraries from incremental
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

The [initial audit](performance-audit.md) and P0 concurrent idle groups found
no consistent excess CPU use. Direct scheduler wakeups remain unmeasured. Check the icon provider's 200 ms timer and other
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
