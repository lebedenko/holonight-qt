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
