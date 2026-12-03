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

A process-local LRU retains up to 16 parsed themes by name and ordered roots.
Selections, including misses, record the metadata, filename indexes and standalone
directories they consulted. Linux inotify invalidates entries that depend on the
changed paths and watches existing ancestors of missing directories. A queue overflow
clears the lookup caches. Lookups through locations that cannot be monitored bypass
the affected caches. The asset LRU stores bounded bytes and content revisions. Inode
and timestamp checks detect in-place edits and atomic replacements. The QML rendered
image cache keys on the content revision and render inputs.

The resolver reads fresh GTK v1 `icon-theme.cache` files as candidate directory indexes.
It checks offsets and chain traversal and uses literal keys for dotted application IDs.
For names ending in `.symbolic`, the resolver caches literal filename matches to account
for GTK's name normalization. Missing, stale or malformed installed indexes fall back
to a directory enumeration held in memory. Installed indexes are read-only inputs.
[GTK icon cache documentation](https://docs.gtk.org/gtk4/gtk4-update-icon-cache.html)

`HnIcon.asynchronous` and `HnIconButton.asynchronousIcon` opt into deferred Qt Quick loading.
Deferred URLs carry the icon theme context, palette, requested size and DPR. Qt Quick
replaces obsolete image requests when the source changes and discards them when the
image is destroyed. The provider resolves, reads, hashes and renders deferred requests
as `QImage` on Qt Quick's image loading thread. The platform icon engine still exposes
synchronous `QIcon` methods.
