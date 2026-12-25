# Everyday desktop performance roadmap

**P2 control and icon creation is next.** After the [P0 desktop baseline](sdd/desktop-performance-baseline/README.md),
[P3](sdd/memory-footprint/README.md) reduced the memory retained by cached SVGs.
Two matched passes saved 6.66 and 9.41 MiB private across the three applications.
Keep milestone IDs stable and investigate one area at a time.

| Order | Area | Objective |
|---|---|---|
| P0 complete | Representative workloads | Establish the cost attributable to HoloNight |
| P3 complete | Memory footprint | Compact retained SVG buffers |
| P1 complete | Application startup | Preserve style selection and retain the installed launch benchmark |
| P2 next | Control and icon creation | Make everyday interfaces cheaper to construct |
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

The [Labwc startup study](sdd/application-startup/README.md) measured a
49 ms cold Quick style difference in both passes. The experimental dependency
split accelerated Widgets but changed the style of a late Quick load.
Keep production selection unchanged and [discovery replacement](sdd/platform-discovery-affinity/README.md)
suspended. Use [installed startup](performance.md#installed-application-startup)
to check future changes.

## P2 — Control and icon creation

Start with repeated theme resolution and palette construction under
`HnIconPalette::colors()`. Confirm the frequency and native cost before
changing caching or invalidation.

Measure standard Qt Quick Controls and shared HoloNight controls, including
repeated creation of menus, dialogs and delegates. Check unnecessary objects,
bindings and repeated calculations. Track initial icon request evaluations,
resolution, tinting and cache reuse separately from live theme changes.
Preserve the [ControlPalette optimization](sdd/control-palette-cache/README.md)
and skip the [rejected focus ring Loader experiment](sdd/button-focus-ring/README.md).

## P3 — Memory footprint

[P3 measurements](sdd/memory-footprint/README.md) also showed 6.68 and 10.03 MiB
of aggregate PSS savings. The reduction was concentrated in private dirty
pages on a host with transparent huge pages enabled. Keep per-control
palette allocation work under P2 and preserve the existing cache semantics.

## P4 — Interaction

Follow up the higher Widgets tab 3 p95 observed during P3 retention runs.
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
