# HnSurfaceFrame resize costs

## Question and method

Can eliminating repeated shape resolution and SVG string construction save at
least 10% of median resize-to-swap time in two independent passes? This study
changes only profiling code. The [original audit](../../performance-audit.md)
resized the window itself. Repeating that workload on software at `07a6354`
gave 3.092 ms for surfaces and 0.888 ms for rectangles. Window management and
update scheduling differ when only the contents resize, so compare variants
within the new workload.

Run from the component root with stable power settings and no parallel builds.

```sh
task perf:build
task perf:rendering
task perf:surfaces
task perf:surfaces
task perf:surfaces -- --desktop
task perf:surfaces -- --desktop
```

Each pass rotates 12 cases over five fresh processes per case. Inside a fixed
920 × 600 window a ten-column grid starts at a nominal span of 798 and steps
through 800 to 918 by twos twice. Each uniform cell is one tenth of the span
by 60 with a one-unit border. Semantic cases use hybrid cards. Mixed cases
subtract 0–9.5 units from width and 0–4 from height across 20 geometry groups
with masks 1–15. Five cells share each group. This intentionally leaves some
reuse possible and assumes grouping is free.

* `surfaceRectangle` draws rounded rectangles as a rendering reference.
* `surfaceResolve` stops after resolution and derived geometry bindings.
* `surfacePath` also constructs the SVG string. Neither case paints a shape.
* `surfaceSharedPath` computes one string per group. Each consumer still has
  its own Shape, ShapePath and PathSvg.
* `surfaceShape` runs a local copy of the full implementation per cell.
* `surfaceProduction` uses the staged control. Append `Mixed` to any name
  for its heterogeneous counterpart.

The generator extracts QML stages from the checkout to keep the formulas
identical. Rebuild the staged install when the source changes. Structural
edits may require adjusting the extraction points. Before timing, compare
geometry and paths for 16 cases including fractional, undersized and inset
surfaces, inherited, rounded, chamfered and hybrid styles, and corner masks.
Compare the rendered halves of the same software window at 1× and 1.25×
before and after changing scheme and shape scale.

Separate `counts.jsonl` runs check 12,000 width changes per case. Independent
stages emit 12,000 resolution or path changes where applicable. Shared cases
emit 120 or 2,400 of each and deliver 12,000 path updates to consumers. Reject
any nonzero QObject descendant delta. The probe also checks staged plugin
paths. Use `--smoke` for six steps and one process per case.

## Results

Qt 6.12.1 RelWithDebInfo on an Intel Core i9-14900HX, offscreen software at
1× and Wayland OpenGL on Mesa Intel RPL-S at 2× and 240 Hz. Each pair shows
pass one / pass two medians in milliseconds from 600 observations per pass.
Step covers the synchronous QML call. Frame includes the call, forced window
update and wait for the next swap notification. It includes pacing and does
not measure physical presentation.

| Case | Software step | Software frame | Desktop step | Desktop frame |
|---|---:|---:|---:|---:|
| Rectangle | 0.101 / 0.103 | 5.460 / 5.476 | 0.146 / 0.156 | 4.154 / 4.157 |
| Resolve | 1.214 / 1.202 | 5.553 / 5.563 | 1.554 / 1.544 | 4.157 / 4.160 |
| Path | 2.278 / 2.276 | 5.646 / 5.649 | 2.065 / 1.945 | 4.167 / 4.166 |
| SharedPath | 0.543 / 0.563 | 5.745 / 5.758 | 0.450 / 0.525 | 4.211 / 4.534 |
| Shape | 1.591 / 1.601 | 5.762 / 5.782 | 1.782 / 1.770 | 4.238 / 4.192 |
| Production | 1.633 / 1.626 | 5.748 / 5.720 | 1.853 / 1.857 | 4.304 / 4.231 |
| RectangleMixed | 0.075 / 0.078 | 5.795 / 5.857 | 0.158 / 0.144 | 4.167 / 4.165 |
| ResolveMixed | 1.226 / 1.192 | 5.564 / 5.537 | 1.546 / 1.488 | 4.163 / 4.157 |
| PathMixed | 2.253 / 2.244 | 5.640 / 5.606 | 1.809 / 1.837 | 4.168 / 4.164 |
| SharedPathMixed | 0.853 / 0.880 | 5.825 / 5.846 | 0.799 / 0.804 | 4.196 / 4.195 |
| ShapeMixed | 1.440 / 1.438 | 5.775 / 5.761 | 1.790 / 1.775 | 4.204 / 4.266 |
| ProductionMixed | 1.462 / 1.470 | 5.771 / 5.786 | 1.817 / 1.778 | 4.482 / 4.245 |

Uniform frame distributions in milliseconds. Initial uses five first actions,
warm uses the remaining 595. First and repeat include 300 frames each.
Tails and maximum below cover all steps. Each run’s report also splits
step and frame distributions by phase, omitting p99 below 100 samples.

| Backend and pass | Case | Initial median | Warm median | First | Repeat | p95 | p99 | Max |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Software 1 | Production | 4.939 | 5.751 | 5.750 | 5.742 | 6.453 | 6.750 | 7.022 |
| Software 1 | SharedPath | 5.822 | 5.744 | 5.737 | 5.757 | 6.135 | 6.336 | 6.612 |
| Software 2 | Production | 5.245 | 5.723 | 5.704 | 5.736 | 6.546 | 6.813 | 6.960 |
| Software 2 | SharedPath | 5.817 | 5.757 | 5.732 | 5.795 | 6.151 | 6.472 | 7.297 |
| Desktop 1 | Production | 35.809 | 4.302 | 4.367 | 4.225 | 9.902 | 15.661 | 42.824 |
| Desktop 1 | SharedPath | 35.015 | 4.208 | 4.215 | 4.197 | 10.197 | 16.227 | 46.607 |
| Desktop 2 | Production | 34.581 | 4.229 | 4.247 | 4.219 | 8.274 | 11.372 | 47.879 |
| Desktop 2 | SharedPath | 35.445 | 4.516 | 4.974 | 4.375 | 11.954 | 16.657 | 44.031 |

Local evidence under `build/perf/` in table order uses runs `20261222-114736-750223`, `20261222-114832-322030`, `20261222-120947-936128`, `20261222-121042-033137`.

## Attribution and decision

1. **Investigate platform startup next.** No surface variant cleared 10%
   repeatably. Uniform sharing saved about 1.1 ms of synchronous work on
   software and 1.3–1.4 ms on desktop. Software frame medians barely moved.
   Desktop improved 2.2% once and regressed 7.2% once, with worse shared p95
   in both passes. Repeated widths gave no consistent production advantage.
   The initial desktop action took roughly eight refresh intervals. The warm
   median was near one interval (4.17 ms), which limits sensitivity.
2. **Keep path reuse as a CPU experiment if a real application needs it.**
   Mixed inputs reduced the synchronous savings to about 0.6 ms on software
   and 1 ms on desktop, even with known groups. Mixed software frame medians
   regressed slightly. Uniform end-of-run private memory fell from about
   22.1 to 18.6 MiB on software and 138 to 135 MiB on desktop. These are
   process snapshots, including differences between local and installed QML.
   All measured QObject deltas were zero. A real cache would add storage,
   lookup and invalidation costs.
3. **Defer changes to the resolver, SVG representation and renderer.**
   The software path-only step exceeded resolution-only by about 1.07 ms,
   yet also exceeded the full production step. Scheduling, CPU frequency,
   binding execution and installed versus local compilation confound simple
   subtraction. Rectangle draws pixels while resolution-only does no painting.
   The six cases cannot establish an exclusive cost for any single stage.

### Diagnostic evidence

Use the [trace commands](../../performance.md#targeted-diagnostics) with the
case names above. IDs below omit the common `20261222-` prefix. Diagnostics
include initialization and run separately from timing. Earlier exploratory
runs with an unbound shared consumer were excluded. The corrected fixture
uses explicit providers and checks every consumer update.

| Offscreen case | Native run | QML run | Creation events | resolvedShape bindings | buildPath calls |
|---|---|---|---:|---:|---:|
| Production | 113104-714891 | 114705-388560 | 1,107 | 12,300 | 24,400 |
| Resolve | 113113-330591 | 114708-501813 | 307 | 12,300 | 0 |
| Path | 113114-244137 | 114709-690075 | 307 | 12,300 | 24,200 |
| SharedPath | 121141-969948 | 121137-799678 | 1,110 | 123 | 242 |

QML profiler ranges include negative durations, so use counts only.
Evaluations outnumber distinct path changes by roughly two to one. The
production and path native reports (`symbols.txt`, self samples on CPU
core PMU) show QV4 string initialization at 3.67% and 3.54% and FastDtoa at
2.33% and 4.20%. Resolution-only shows JavaScript expression evaluation at
5.46%. Production ShapeResolver::resolve itself accounts for 0.33%, excluding
the binding and conversion work around it. Sharing still leaves SVG conversion
(QGuiSvg::toDouble at 1.69%). These short profiles include unsymbolized
library internals and separate core and atom PMUs. Treat them as evidence of
work performed, with limited precision for ranking small costs.

Desktop scene graph timing runs for production (114650-411514), local shape
(114653-134108), shared path (121135-276818) and rectangle (114655-005528)
reported warm median sync and render of 0 ms at whole-millisecond resolution.
After dropping two startup records, median swap waits were 0, 0, 1 and 3 ms
respectively. Waiting can absorb cheaper preparation. This trace cannot rule
out sub-millisecond renderer costs or quantify GPU execution.
