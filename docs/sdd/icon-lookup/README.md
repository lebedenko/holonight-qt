# Icon lookup and rendering

Set `HOLONIGHT_ICON_TRACE` to an absolute filename to enable JSON Lines lookup tracing
for a process. For the shell, set it in a temporary user-service drop-in and restart the
service. The destination must have an existing parent directory. Tracing is off when
the variable is unset or empty. The writer appends batches on a worker thread and caps
the pending queue. Named requests include dimensions, scale, outcome, selected theme
and matched name where available. Direct sources are redacted. The shell also records
successful generic executable substitutions. Keep captures in a local directory and
use `python3 scripts/summarize-icon-trace.py <capture>` to tabulate them.

Selection uses the existing precedence, inheritance, name shortening, size scoring
and extension ordering. A process-local LRU stores selections, including misses. Linux
inotify watches theme and fallback directories and invalidates selections and indexes
on relevant filesystem changes. The asset LRU stores bounded bytes and their content
revisions. Inode and timestamp checks detect in-place edits and atomic replacements.
The QML rendered image cache uses the content revision together with render inputs.

The resolver reads fresh GTK v1 `icon-theme.cache` files as candidate directory indexes.
It checks offsets and chain traversal before using the index. Missing, stale or malformed
files fall back to a directory enumeration held in memory. Directory ordering and size
selection still come from `index.theme`. The installed indexes are read-only inputs.
[GTK icon cache documentation](https://docs.gtk.org/gtk4/gtk4-update-icon-cache.html)

`HnIcon.asynchronous` and `HnIconButton.asynchronousIcon` opt into deferred Qt Quick loading.
Deferred URLs carry the icon theme context, palette, requested size and DPR. Qt Quick
replaces obsolete image requests when the source changes and discards them when the
image is destroyed. The provider resolves, reads, hashes and renders deferred requests
as `QImage` on Qt Quick's image loading thread. The platform icon engine still exposes
synchronous `QIcon` methods.
