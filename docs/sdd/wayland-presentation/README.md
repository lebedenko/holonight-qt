# P4.9 — Wayland presentation feedback

## Question and boundary

Does integration or styling increase request-to-display time or cost refresh
opportunities on the physical NVIDIA desktop? A viewport paint, a Qt Quick
swap and a compositor presentation describe different points in the pipeline.
Use one staged build and keep the application code, style implementations,
render loop, affinity, display, power policy and caches unchanged. This is
a benchmark-only client of the installed presentation-time protocol.

## Measurement path

The existing generic plugins use Qt's Wayland application, private window
and screen interfaces. Bind presentation v2 on the native display, verify
the monotonic clock before timing and retain the original surface. Qt owns
event dispatch. Capture GL renderer and version with the current Quick
context. Widgets paint through the raster backing store.

Each process reserves stable step records. Stamp the request and synchronous
call with integer monotonic nanoseconds. Check the list position, selected
page or window and content geometry at submission and again after the frame.
Ignore earlier synchronizations with stale geometry. Request feedback on
the viewport paint event or during Quick afterSynchronizing while the GUI
thread is blocked. The render thread passes its swap timestamp back by
queued invocation. Only the GUI thread processes feedback and writes JSON.
The local step index identifies each request even when Wayland reuses a
proxy ID. Preserve wire high and low words for seconds and refresh counters.

Advance continuous work on the corresponding surface frame callback and
local paint or swap. Drain outstanding presentation replies at the end.
A discard is a valid outcome. A timeout, incorrect output, changed surface
or ambiguous association invalidates the round. Separate client traces
must show a buffer-bearing target commit for each request, in order.
Keep tracing and file output outside measured work.

## Design and acceptance

Use the [profiling guide](../../performance.md) for host requirements and
commands. Compare A (Fusion without integration), B (Fusion with integration)
and C (full HoloNight) on Dark at shape scale 1.0. Keep the shared Quick
controls in every case. Rotate ABC, BCA, CAB twice and reverse each triple
in pass two. Each fresh process runs 40 warm-up updates then 120 measured
updates. In each 40-step cycle move 20 steps out and 20 back.

* Scroll the Widgets Navigation list four logical pixels per step.
* Traverse the Quick Navigation list in twentieths of its measured range.
* Resize gallery Settings & Feedback from 1000 × 660 to 800 × 580 and back.

Measure CPU across process threads and elapsed time from the first measured
request through final drain. Separately warm the Quick demo and launch C
12 times per offset per pass, rotating 8, 12 and 16 ms after the first swap.
The GUI handler for the first swap sleeps until the absolute monotonic
deadline before injecting the click. This holds queued GUI work during
the remaining synthetic delay. It measures controlled launch phases,
not arbitrary asynchronous input delivery. Reject hardware-run offsets
outside ±1 ms. Record the initial frame separately
from the Input → Text transition. Compare action CPU, input to swap, input
to presentation and first swap to Text presentation across phases.

Reduce each process independently. Compute median and nearest-rank p95
latencies and presentation intervals. Count sequence delta minus one between
successive presentations. With missing counters, round elapsed time to the
nearest number of preceding refresh periods and report estimates separately.
Report flag coverage including hardware clock and completion. A compositor
estimate cannot establish physical input or photon latency.

Pair by round within each pass. Bootstrap the median paired difference
5,000 times with seed 20261224. Investigate B−A, C−B or C−A separately
only when the same workload, pair and metric show positive 95% intervals
in both passes and either a median paired latency increase of at least 5%
(median or p95), more counter-confirmed gaps, or more discards. CPU alone
cannot trigger a recommendation. Keep production behavior unchanged.
