# Automatic Quick Controls style through the platform theme

`qholonight` selects `Holonight` during platform-theme creation when Qt Quick
Controls resolves to its implicit default. Qt's default-style flag distinguishes
that case from an explicit style with the same name, including Fusion on Linux.
Qt parses the GUI command line after it may have created the platform theme, so
the plugin also checks for Qt's `-style` argument. Applications can still call
`QQuickStyle::setStyle()` before importing Controls. The provider uses Qt private
APIs under the same host Qt version contract as its existing platform integration.

The plugin derives its expected QML root from its loaded library location and
the configured relative install layout. It checks Qt's startup import path order
for the installed `Holonight`, `Holonight.Core`, `Holonight.Controls` and
`Holonight.impl` module descriptors and their adjacent plugins. This works with
relocated installation prefixes and rejects a missing module or a descriptor
from another prefix. Application changes to individual engines' import paths
after platform initialization are outside this startup check.

The installed consumer test checks Button and TextField origins in fresh
processes for automatic selection, environment, configuration, command-line
and application choices, missing or incomplete modules, a shadowed module, and
an unavailable platform theme.
