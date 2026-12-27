# P4.10 — Quick Navigation scrolling

Test whether taller rows and greater travel move delegate creation across
cache boundaries and delay presentation. Keep the 21 entries, viewport,
selection, scrollbar and interaction unchanged. Restrict any eventual
change to reuse or bounded buffering on this demo list.

Use the P4.9 staged Quick process, Dark at shape scale 1, and its physical
Labwc / DP-1 / NVIDIA validation and feedback association. Compare Fusion
without integration (A), integrated Fusion (B) and full HoloNight (C).
G0 traverses the native range. G1 stops at 374 logical pixels. G2 fixes
row height to the largest native measurement at the original viewport.
G3 also applies C's resolved family and point size. Use benchmark fixtures
for overrides. Keep the production binary for native reference runs.

Screen V0 (default), V1 (reuse), V2 (zero buffer, diagnostic control
only), V3 (double buffer), V4 (full measured range rounded up, verify
21 live rows) and V5 (double buffer with reuse) under C. Compare events
by identity, direction and step with render stages and swaps. Geometry
notifications do not count internal layout passes. Separate lifecycle
and memory probes from timing. If stalls persist without turnover,
profile synchronization, rendering and swap wait independently.

Use one warm-up and three measured cycles of 20 steps each way. Rotate
three fresh launches per screening configuration. Rank by presentation
p95, multi-refresh fraction then retained private memory, preferring
reuse on ties. Confirm at most two candidates against V0 in A/B/C.
Repeat with the actual staged change versus the saved installation.
Each comparison uses six matched rounds per pass, reversing order in
pass two. Require 75% host idle before rounds and during every process.
Keep failed attempts and stop after three failed tries. Arrange quiet
windows after protocol preflight. Keep unrelated work outside them.

Analyze independent processes per pass with paired median differences
and 5,000 bootstrap draws (seed 20261224). Keep timestamp estimates
separate from sequence gaps. Both C passes need p95 below 35 ms,
at least 5% paired improvement with 95% interval excluding zero,
under 5% multi-refresh intervals and no discards. Reject reproducible
regressions over 5% in median latency, Fusion presentation, startup,
first opening, scrolling CPU or elapsed time, or over 1 MiB additional
median private memory. Require stable retention through 100 cycles,
at most 21 live delegates, correct labels, highlight, pointer, keyboard
and scrollbar operation. Compare both styles at 100/125/150/200% and
exercise larger fonts. Combine policies only for demonstrated additional
benefit. Keep current behavior if none qualify. Leave P4 open if evidence
is unreliable.
