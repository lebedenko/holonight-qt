# Local Qt performance audit

Measure shared startup, control creation and idle work before changing production code.
This milestone covers only this Qt provider on Linux. Consumer impact is inferred
from the shared code paths and must be checked separately in applications.

## Decisions and interfaces

* `profile` inherits the development feature set with optimized code and debug symbols.
  Only the dedicated `profile-qml` Quick probes enable the debugging service.
  Neither the probe executables nor the benchmark fixtures have install rules.
* Keep GUI and Widgets executables free of linked Quick dependencies. Build four
  variants of the startup probe and change only the runtime environment within
  each comparison. Take measurements in fresh processes to reset Qt global state.
* Stage the build once. Each run owns an appearance file, generated fixtures and
  append-only samples. The driver holds each process at a line-oriented handshake
  while reading Linux process data. It verifies loaded paths before releasing it.
  The only external HoloNight library expected is the installed config dependency.
* Frame swaps provide an observable endpoint across software and accelerated
  renderers. They include scheduling and compositor effects. A fixed number of
  interactions makes runs comparable even if a slow system takes longer.
* Keep diagnostics separate. Traced durations, QML debugging and overdraw
  visualization can change workload costs. Retain unmodified samples and report
  nearest-rank tails, medians and population standard deviations.

## Acceptance

Run the [profiling guide](../../performance.md) locally, compare two independent
runs, and check staged plugins, reader counts, signal fan-out and resolver traces.
Capture desktop idle and rendering separately. Record limitations and ranked
findings in the [audit](../../performance-audit.md). Run native and container
acceptance including the existing QML policy checks. No hardware timing gates,
release changes, public APIs or consumer edits belong in this milestone.
