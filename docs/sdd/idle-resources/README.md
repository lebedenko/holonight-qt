# P5 — Idle resources and scheduler wakeups

Start from e845bc9. Preserve the staged tree in build/perf/original-e845bc9.
A provider samples QIcon context and drains artwork events every 200 ms.
Test whether this causes avoidable work in the installed applications. Check
watchers, rendering, animation and settled binding starts independently.

## Measurement boundaries

Keep W7 and perf:idle unchanged. Use perf:idle-resources for fresh processes.
Compare an empty window, shared controls, icon workloads, provider lifetimes,
two engines, animation and document changes offscreen. Count timer owners
and suppress polling only in disposable diagnostic processes. Keep tracing,
profiling and Qt observers outside physical samples. Use three replicates
with 5 s settling and 20 s observation. Smoke only tests the driver.

Collect Widgets, Quick and gallery together on their initial pages with
Dark and shape scale 1. A disables platform integration under Fusion, B
enables it under Fusion and C also enables the style. Shared components can
run in all cases. On the P4.10 desktop rotate ABC three times, reverse order
in pass two and allow three attempts per complete round. Settle 10 s and
sample 25 s with at least 75% host idle. Reject interaction, changed display,
process exit, missing counters, changed thread identities or counter resets.

Require calibrated per-thread scheduler wakeups. Record the initial sysctl,
obtain separate approval per physical window and restore and verify it on
exit. Leave P5 open if unavailable. Context switches, timeslices and event
dispatcher signals answer different questions. Report process CPU seconds
and wakeups per hour and over eight hours. System idle states and accessible
package energy cannot establish battery life.

## Scheduler lifetime

Serialize physical windows with a nonblocking lock on the scheduler sysctl.
Leave an enabled setting unchanged. For an initial zero, use one graphical
authorization to start a transient system service. Run fixed sysctl commands
in ExecStartPre and ExecStopPost around a cat process reading an inherited
pipe. Only the unprivileged collector holds the writer. EOF covers collector
death and RuntimeMaxSec bounds an abandoned window to 720 or 1,200 seconds.
Require active service state and an enabled readback before calibration
(0 sleeping and 20 synchronized wakes). Close the pipe and check both
service termination and the original setting independently. Save incomplete
metadata before startup. Exclude interrupted runs, missing rounds, failed
calibration and unverified cleanup from paired decisions.

## Decision

Require recoverable cost in both passes of at least one wakeup/s or 0.5 CPU
s/h. Prefer skipping genuinely unused monitoring, then consider shared
sampling or event-driven artwork invalidation independently. Preserve 200 ms
unsignaled theme and fallback detection, direct revision observers, lookup
and watch failure semantics, deferred identity, hidden recovery and teardown.

For a qualifying change compare six balanced C pairs per pass, reversed in
pass two, with 30 s observations. Use 5,000 paired bootstrap draws per pass
(seed 20261224). Require a 95% interval excluding zero and the absolute floor
plus 20% wakeup or 10% CPU improvement. Reject repeatable untargeted losses
above 5% and the absolute floor, startup or first icon losses above 5%,
median private growth over 1 MiB per process, lifecycle growth, new recurring
work or visual or responsiveness changes. Check both styles and scales
1, 1.25, 1.5 and 2. Only close with reliable evidence of a verified gain
or insufficient safe benefit.

## Outcome

Both calibrated passes completed and the original scheduler setting was
verified. The two Quick processes each woke about five times per second
across A, B and C. No safe recovery met the advancement threshold.
Keep the existing 200 ms polling and close P5. The
[physical baseline and suppression results](../../performance-roadmap.md#calibrated-physical-baseline)
record the decision and its limits.
