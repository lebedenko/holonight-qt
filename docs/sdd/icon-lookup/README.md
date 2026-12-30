# Icon lookup and rendering

Set `HOLONIGHT_ICON_TRACE` to an absolute filename to enable JSON Lines lookup tracing
for a process. For the shell, set it in a temporary user-service drop-in and restart the
service. The destination must have an existing parent directory. Tracing is off when
the variable is unset or empty. The writer appends batches on a worker thread and caps
the pending queue. Named requests include dimensions, scale, outcome, selected theme
and matched name where available. Direct sources are redacted. The shell also records
successful generic executable substitutions. Keep captures in a local directory and
use `python3 scripts/summarize-icon-trace.py <capture>` to tabulate them.

The first `index.theme` in search-root order defines a theme's directories and
inheritance. The resolver searches those directories across all roots so a user can
override icons without copying the theme index. It prefers a logical size match at
the requested scale, then compares physical size ranges using the full DPR. Equal
ranks retain root, directory and extension order. Each theme is exhausted before
following its inheritance.

Separate main-thread and worker LRUs each retain up to 16 parsed themes by name
and ordered roots. Each owns its inotify descriptor and publishes immutable
selections after draining raced changes. The existing provider timer reads an
atomic artwork revision and coalesces background drains across engines. The
asset cache lock covers only lookup and publication. Reading, hashing and
visibility checks happen outside it.
Selections, including misses, record the metadata, filename indexes and standalone
directories they consulted. Linux inotify invalidates entries that depend on the
changed paths and watches existing ancestors of missing directories. A queue overflow
clears the lookup caches. Lookups through locations that cannot be monitored bypass
the affected caches. The asset LRU stores bounded bytes and content revisions. Inode
and timestamp checks detect in-place edits and atomic replacements. The QML rendered
image cache keys on the content revision and render inputs.

The resolver uses fresh GTK v1 `icon-theme.cache` entries as positive directory hints
after checking offsets and chain traversal. It visits candidate directories by size and
DPR rank, then by search-root and declared-directory order. If the index omits the
requested name for a directory that can still win, the resolver probes the supported
exact filenames there. This handles dangling aliases and literal `.symbolic` names
that GTK may omit or normalize. A bounded cache per root records filename presence
and absence by directory for reuse across sizes and DPRs. Missing, stale or unusable
cache headers trigger directory enumeration. If enumeration fails, the resolver
probes candidate filenames and bypasses the affected caches.

Each watched root holds an owned snapshot of its fresh GTK cache, read with a
32 MiB limit. `libholonight_gtk_icon_cache` decodes the directory table and
walks the requested UTF-8 name's bucket. The resolver reuses that name's hints
while considering candidate directories. A malformed bucket disables hints
for that snapshot and falls back to exact filename probes. Watches still
invalidate snapshots and selections when their dependencies change. Installed
plugins locate the helper relative to their install directories, and static
`HolonightQt::Icons` consumers receive it through the exported link dependency.

Theme directories, metadata and icon aliases share a component-by-component symlink
walker. It watches each parent before resolving the next component and records the
intermediate links and final target as dependencies. A missing target's existing
ancestors are watched so a dangling alias can become usable without a listing change
in the theme. The resolver checks artwork availability again after registering those
watches. Cycles and paths that cannot be monitored bypass the affected caches.
[GTK icon cache documentation](https://docs.gtk.org/gtk4/gtk4-update-icon-cache.html)

`HnIcon.asynchronous` and `HnIconButton.asynchronousIcon` opt into deferred Qt Quick loading.
Deferred URLs carry the icon theme context, palette, requested size and DPR. Qt Quick
replaces obsolete image requests when the source changes and discards them when the
image is destroyed. Set the application property `holonightDeferredIcons` before creating QML
engines to opt in by default. Applications that omit it keep synchronous
defaults. An explicit property assignment on a control takes precedence.

The `hndeferredicons` provider returns a cancellable response immediately.
Qt's global pool resolves, hashes and renders into a QImage. Jobs own their
inputs, renderer and promise while a surface retires. A future watcher
publishes the result on the reader thread after response registration.
Cancellation still delivers one completion. If the reader exits before
delivery, it retires the response and the job can finish independently.
Exercise both cases in `DeferredIconCompletesOnReaderEvenAfterCancellation`.
Concurrent requests share a
result by context, generation, ordered names, dimensions, DPR and rendering
inputs. Request IDs remain per consumer. Exercise concurrent misses, live
replacement, theme changes, hidden items and engine destruction during a
delayed search. Verify the platform engine and synchronous `hnicons` paths
remain available.

## Measuring cache reuse

From the component checkout, build the opt-in probe and run the Python driver on
Linux with `strace` installed and permission to trace child processes.

```sh
cmake --build build/dev --target holonight_icon_lookup_probe
python3 scripts/measure-icon-lookups.py build/dev/tests/holonight_icon_lookup_probe
```

The probe is available in test builds. The driver runs outside CTest and makes a fresh
temporary fixture and trace for each update size. It uses `HOLONIGHT_ICON_TRACE` to
count selection hits and misses, and uses filesystem syscalls within the fixture
to count completed directory scans (`getdents64` at end of directory), successful
read-only metadata opens and reads returning artwork bytes. Timings are wall-clock
measurements under `strace`. The driver checks the selection and filesystem counts.

Each run warms 128 selections across four directories and one selection in an
unrelated theme. It adds one or 32 icons to the main theme and replays the original
128 requests before looking up the control, replaying again and resolving the new
icons. New names, sizes and DPRs reuse theme metadata and filename indexes. Only
the new name needs an artwork read. The first replay after either update rebuilds
the main theme's index once and reselects all 128 icons from the cached artwork.
The unrelated theme retains its selection.

| Phase | Hits | Misses | Scans | Metadata opens | Artwork reads | 1 icon (ms) | 32 icons (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Cold | 0 | 1 | 4 | 1 | 1 | 4.378 | 2.493 |
| New name | 0 | 1 | 0 | 0 | 1 | 0.387 | 0.158 |
| New size | 0 | 1 | 0 | 0 | 0 | 0.111 | 0.140 |
| New DPR | 0 | 1 | 0 | 0 | 0 | 0.108 | 0.046 |
| Warm variants | 4 | 0 | 0 | 0 | 0 | 0.292 | 0.172 |
| Prime 128 selections and control | 2 | 127 | 1 | 1 | 127 | 26.253 | 24.120 |
| Warm | 128 | 0 | 0 | 0 | 0 | 5.230 | 6.779 |
| First replay | 0 | 128 | 4 | 0 | 0 | 6.046 | 7.673 |
| Unrelated control | 1 | 0 | 0 | 0 | 0 | 0.026 | 0.035 |
| Second replay | 128 | 0 | 0 | 0 | 0 | 3.086 | 3.351 |
| Look up newly added icons | 0 | 1 / 32 | 0 | 0 | 1 / 32 | 0.094 | 2.751 |

### Comparing installed themes

Pass `--baseline` and `--workload` to the driver to compare two probes against
the same installed themes. The workload is a headerless TSV with icon name, square
logical extent and DPR. The default themes are HoloNight, HoloNight-Dark and
breeze-dark. Both probes use `/usr/share/icons`, `/usr/share/pixmaps` and the
Papirus-Dark fallback theme. Each theme and binary starts in a fresh process.
Review any differing paths printed with the corresponding theme and request.

The following example builds both probes with the same options and Qt dependencies,
substituting the baseline resolver source for the first binary.

```sh
mkdir -p build/icon-replay
git show 8b48ab9:src/icons/iconthemeresolver.cpp > build/icon-replay/resolver-8b48ab9.cpp
for variant in baseline updated; do
    resolver=src/icons/iconthemeresolver.cpp
    if [ "$variant" = baseline ]; then
        resolver=build/icon-replay/resolver-8b48ab9.cpp
    fi
    c++ -std=c++23 -O2 -fPIC -Isrc/icons tests/icon_lookup_probe.cpp "$resolver" \
        src/icons/iconlookuptrace.cpp $(pkg-config --cflags --libs Qt6Gui Qt6Core) \
        -o "build/icon-replay/$variant"
done
python3 scripts/measure-icon-lookups.py build/icon-replay/updated \
    --baseline build/icon-replay/baseline --workload path/to/broad-workload.tsv
```

The original comparison of `8b48ab9` and `5e3e158` used 1,572 requests per theme
and produced identical selected paths for all 4,716 requests. Both resolver versions recorded zero selection hits on this
workload. The table shows scans within the search roots, including the extra cold
scans from supplementing fresh GTK indexes. Metadata opens and artwork reads are the
same for both versions. Timings are from a matched Debug build and include process
startup and trace output.

| Theme | Baseline scans | Updated scans | Metadata opens | Artwork reads | Baseline (ms) | Updated (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| HoloNight | 0 | 799 | 6 | 1,174 | 320.8 | 449.1 |
| HoloNight-Dark | 0 | 881 | 8 | 1,174 | 358.6 | 421.1 |
| breeze-dark | 0 | 813 | 6 | 1,193 | 380.7 | 465.5 |

## Ordered theme requests

Link `HolonightQt::Icons` and include `<holonight/icons/iconthemeresolver.h>`.
`Holonight::IconThemeResolver::resolve(name, size, dpr)` returns a
`ResolvedIcon` containing the matched name, file path, bounded bytes and content
revision. Test `isValid()` before use. Large raster files can have empty bytes
and are decoded by path. A miss returns an empty result.

A string tries the full name, then removes one trailing hyphen segment at a
time, including a final `-symbolic`. Shortened searches skip Applications and
MimeTypes directories. A QStringList supplies the complete order with no
shortening. Use one element for exact lookup. Each candidate searches the active
theme and parents, fallback theme and parents, hicolor and standalone paths
before the next candidate. For example, an inherited SSD wins over an active
generic disk. This specificity policy follows the
[Qt loader](https://github.com/qt/qtbase/blob/v6.12.1/src/gui/image/qiconloader.cpp)
with [freedesktop naming](https://specifications.freedesktop.org/icon-naming/latest/)
and [theme metadata](https://specifications.freedesktop.org/icon-theme/latest/).
Malformed and empty artwork falls through. Validation uses original paint so
transparent palette overrides remain valid. The platform engine reports the
matched name and applies symbolic treatment according to that name.

In Holonight.Core choose one input per HnIcon. Use `name` for automatic lookup,
`names: ["drive-harddisk-solidstate-symbolic", "drive-harddisk"]` for ordered
fallback, or `source` for a file, resource or original provider URL.
`resolvedName` stays empty for pending, missing and explicit source requests.
`HnIconProvider.resolve` accepts either themed input plus optional extent and
DPR. Observe `themeRevision` when using the invokable in a live binding.

Selections are cached per candidate and shortening policy. Replaying them in
order rechecks earlier misses. The provider samples QIcon settings and watched
filesystem changes every 200 ms to cover changes without a Qt theme event.
Synchronous requests carry the selected path and revision. Deferred URLs carry
the complete search context, candidates and a request ID. Only the current
request can publish a completed name. Hidden deferred items release their URL.
The QML pixel regression covers both paths, fallback-only changes, late files,
replacement, candidate changes and muted semantic rendering.
