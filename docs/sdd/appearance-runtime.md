# Shared Qt appearance runtime

## Ownership and startup

Plugins and QML modules load one internal shared library. Its weak handle refers to an application child
that owns one reader per resolved configuration path until application teardown. Resolve the path on
acquisition so a changed environment selects a different reader. Keep the logical path across symlink
retargeting. The public static Appearance library continues to support independently owned readers.

Only the application thread accesses the registry. Acquisition stops during shutdown. During early QPA
construction the reader loads synchronously and DocumentWatcher queues attachment if there is no event
dispatcher. Quick style initialization can run while the GUI thread waits for the QML loader. It uses
an existing GUI-thread snapshot when accessible and otherwise decodes a document without watching or
blocking on the GUI thread. A queued subscription reconciles the palette after loading. Quick disconnects
its own connection on unregister. Engine singletons and Widgets styles use their own receiver lifetimes.
The platform theme owns a QObject connection context because QPlatformTheme has no QObject lifetime.

## Publication

Startup and bootstrap fall back to canonical defaults. Reload retains the last valid value on failure.
Diagnostics have their own change signal. After equality suppression, publish the snapshot and revision
before appearanceChanged, then emit the applicable palette, theme and shape signals in that order.
Platform consumers compare effective palette, fonts and icon settings before notifying Qt. The icon engine
can read the updated snapshot immediately. Explicit application palette roles still take precedence.

## Deployment and compatibility

Install the runtime beside the GTK icon cache. Plugins resolve the library directory relative to their
own location. The static Icons target carries the link dependency through the package export. Runtime
headers stay internal. The Quick image provider belongs to Core and its tests.

Qt upgrades require checks of GuiPrivate QPA theme, dialog and window-system interfaces, QuickPrivate
palette handling, QuickControls2Private style selection and plugin hooks, and QuickTemplates2Private
theme storage. Quick writes the system palette through QQuickThemePrivate after setPalette so that the
application resolve mask overrides configured defaults. Verify this against explicit and translucent
roles, runtime style selection and relocated modules whenever Qt changes.

## Acceptance

Run the development preset with both examples and Qt 5 probes. Exercise fatal-warning bootstrap,
multi-engine reload and teardown, invalid and atomic replacements, symlink recovery, both runtime styles,
and isolated and relocated package tests. Run `python3 scripts/measure-startup.py > build/startup.jsonl`
on Linux. Each fresh installed process reports elapsed microseconds through initial event processing,
resident KiB, mapped Qt libraries and inotify descriptors watching the fixture inode. Expect one watcher
for each themed process and zero for the unthemed control. Use repeated measurements to assess startup
before reconsidering QQmlEngine import discovery.
