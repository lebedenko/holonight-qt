# HoloNight

For current build, test, container acceptance and provider workflows, see [DEVELOPMENT.md](DEVELOPMENT.md).

HoloNight Qt Theme is the Qt/Qt Quick Controls theme component of the broader HoloNight desktop visual system.

This repository contains only the Qt theme implementation. The shell, icon theme, and GTK theme are planned as separate repositories.

## Screenshots

| Input | Navigation | Containers |
|:---:|:---:|:---:|
| ![Input controls](assets/images/input.png) | ![Navigation](assets/images/navigation.png) | ![Containers](assets/images/containers.png) |

| Text | Feedback |
|:---:|:---:|
| ![Text](assets/images/text.png) | ![Feedback](assets/images/feedback.png) |

## Layers

| Layer | Output | Activation |
|---|---|---|
| `src/style/` | `libholonight.so` — QStyle plugin | Selected by the platform theme |
| `src/platformtheme/` | `libqholonight.so` — QPlatformTheme plugin | `QT_QPA_PLATFORMTHEME=holonight` |
| `qml/` | QQC2 style components, design-system primitives, and reusable composites | `import QtQuick.Controls as Controls`, `import Holonight.Core`, `import Holonight.Controls` |
| `palette/` | `libholonight_palette.a` — shared color tokens | static dependency |
| `config/` | Qt appearance projection, reader, and theme catalog | consumed by platform theme, style, and QML |

System-wide activation uses the platform theme for Qt Widgets and for the automatic Quick Controls
style in compatible Qt 6 apps. Explicit Quick Controls selections take precedence.

KDE color schemes are also installed to `share/color-schemes`: `HoloNight Dark`, `HoloNight Light`,
`HoloNight Mocha`, `HoloNight Latte`, `HoloNight Storm`, `HoloNight Day`, `HoloNight Ember`, `HoloNight Sol`,
`HoloNight Cyber D`, `HoloNight Cyber L`, `HoloNight Dracula`, `HoloNight Alucard`, `HoloNight Frost`,
`HoloNight Snow`, `HoloNight Canopy`, and `HoloNight Glade`.

## Palette

HoloNight ships a scheme catalog selected with `tokensForScheme(ThemeSchemeKind)`: **HoloNight Dark**,
**HoloNight Light**, **HoloNight Mocha**, **HoloNight Latte**, **HoloNight Storm**, **HoloNight Day**,
**HoloNight Ember**, **HoloNight Sol**, **HoloNight Cyber D**, **HoloNight Cyber L**, **HoloNight Dracula**,
**HoloNight Alucard**, **HoloNight Frost**, **HoloNight Snow**, **HoloNight Canopy**, and **HoloNight Glade**.
`appearance/scheme` is the canonical config selector; legacy `appearance/mode` is only used as a fallback when no
valid scheme is present. All resolved colors and metrics originate in `palette/holonight/palette.h`, and
downstream layers consume that token model rather than hard-coded color values.

The preferred public token roles are canonical names such as `background`, `surface`, `surfaceElevated`, `surfaceRaised`, `textPrimary`, `textMuted`, `borderPassive`, `borderActive`, and `borderFocus`. Older names such as `surfaceVariant`, `surfaceContainer`, `onSurface`, `outline`, and `textSubtle` remain available as deprecated compatibility aliases.

Key HoloNight Dark defaults:

| Role | Value | Usage |
|---|---|---|
| `background` | `#0C1118` | Main window/background plane |
| `surface` | `#131A24` | Views, text fields, and recessed base surfaces |
| `surfaceElevated` | `#18212D` | Cards, alternate rows, side/status panels |
| `surfaceRaised` | `#202B39` | Buttons, menus, popovers, raised controls |
| `textPrimary` | `#E7EDF5` | Normal text and icons |
| `textSecondary` | `#C5D0DE` | Secondary readable text |
| `textMuted` | `#8D99AD` | Placeholder and inactive text |
| `textDisabled` | `#5B6678` | Disabled UI text |
| `primary` | `#3A81F2` | Selection/link fill |
| `borderFocus` | `#56D7FF` | Keyboard focus only |
| `borderActive` | `#3A81F2` | Current, selected, or active border |
| `borderPassive` | `#36465A` | Passive frames and separators |

The token model also includes semantic status colors, overlay/effect tokens, radius and metric tokens, workspace indicators, and ANSI terminal colors. See [`docs/theme-tokens.md`](docs/theme-tokens.md) for the full schema, deprecated alias mapping, Qt palette mapping, variant status, and future `config.toml` shape.

WCAG AA contrast (4.5:1) is enforced by the test suite for text and selection pairs. Non-text UI components such as focus rings and active borders are tested at the WCAG 1.4.11 threshold of 3:1. Known intentional deviations from the design-system color table are documented in [`docs/holonight-design-deviations.md`](docs/holonight-design-deviations.md).

## Requirements

- Qt 6.11+ with private development components matching the public Qt version exactly
- CMake 3.25+
- Ninja
- Installed GTest >=1.14 with its CMake CONFIG package (for tests; GMock is not required)

## Build from source

When CMake finds HolonightSearch, command palettes match unordered terms across
titles, aliases, keywords, categories and command IDs. Exact aliases and titles
retain priority. The coordinated build supplies this optional provider.

```bash
cmake -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/dev -j$(nproc)
sudo cmake --install build --prefix /usr
```

Install to a local prefix (no sudo, useful during development):

```bash
cmake --install build --prefix ~/.local
```

With [Task](https://taskfile.dev):

```bash
task install:system   # Release build → /usr (sudo)
task install:local    # Debug build → ~/.local
```

## Usage

```bash
QT_QPA_PLATFORMTHEME=holonight \
QT_QUICK_CONTROLS_STYLE=Holonight \
your-qt-app
```

To make this permanent, export both variables in your compositor environment (for example,
`~/.config/hypr/hyprland.conf`, `~/.config/sway/config`, or `/etc/environment`). The different
casing is intentional: `holonight` is the platform plugin key and `Holonight` is the
case-sensitive QML style URI.

Do not export `QT_STYLE_OVERRIDE=holonight` globally. It bypasses platform-theme style selection
and is unsupported for hybrid Widgets/Qt Quick applications. A Widgets-only application may use
it as a command-local override:

```bash
QT_STYLE_OVERRIDE=holonight widgets-only-app
```

### Portal file dialogs (Qt 6)

With `QT_QPA_PLATFORMTHEME=holonight`, standard Qt file and folder dialogs use
the desktop portal broker's configured FileChooser backend. Applications need
only their existing Qt dependencies. HoloNight retains its appearance settings;
portal routing remains desktop configuration.

If portal discovery fails (three-second timeout), directory selection is
unsupported, or Qt cannot export the supplied parent window, Qt uses its built-in
dialog. Errors after submission reject the request without opening another
chooser. There is no timeout while the user chooses files. Per-dialog
`DontUseNativeDialog` and application-wide `AA_DontUseNativeDialogs` remain
effective. Backend presentation may ignore custom views or sidebar settings.

Diagnostics use the `holonight.portal.filedialog` logging category and identify
discovery, parent export, subscription, submission, request-path, service loss,
or malformed-response failures. Set `QT_FORCE_STDERR_LOGGING=1` to see them in a
terminal. The feature also builds with `BUILD_WAYLAND=OFF`.

Run `ctest --test-dir build/dev -R 'holonight_portal_|holonight_platformtheme_bootstrap'`
for private-bus and Qt consumer checks; `holonight_package_install_test` repeats
consumer probes against a staged installation. See the
[local design and native acceptance procedure](docs/sdd/portal-file-dialogs/README.md).

### Compatibility

| Consumer | Expected result | Boundary |
| --- | --- | --- |
| Qt Widgets | HoloNight through the platform theme | The application must honor platform-theme selection |
| Runtime-style Qt Quick Controls | HoloNight through the platform theme | Qt must resolve the matching installed HoloNight QML modules and leave style selection open |
| Hybrid Widgets and Qt Quick | Both surfaces can use HoloNight through the platform theme | Global `QT_STYLE_OVERRIDE` is unsupported |
| Compile-time third-party Qt Quick style | The third-party style remains authoritative | HoloNight does not force replacement |
| Custom-painted controls | Application rendering remains authoritative | Palette adoption is application-specific |
| Static application | Works only when the required HoloNight plugins and modules are linked and discoverable | Environment variables cannot add missing code |
| Non-Qt toolkit | Unchanged | Outside HoloNight's scope |

## Configuration

HoloNight loads user-facing theme configuration from:

```text
~/.config/holonight/appearance.toml
```

`HOLONIGHT_APPEARANCE_FILE` can point at another file for testing. It is the only supported configuration override.
The canonical token schema and Qt palette mapping are documented in [`docs/theme-tokens.md`](docs/theme-tokens.md).

Use the versioned canonical TOML schema:

```toml
version = 1

[theme]
scheme = "holonight-dark"
accent = "blue"

[typography]
ui_family = "Inter"
ui_size = 12
monospace_family = "JetBrains Mono"
monospace_size = 12
title_family = "Audiowide"
title_size = 10
display_family = "Rajdhani"
display_size = 24
```

Supported appearance schemes are `holonight-dark`, `holonight-light`, `holonight-mocha`, `holonight-latte`,
`holonight-storm`, `holonight-day`, `holonight-ember`, `holonight-sol`, `holonight-cyber-d`, `holonight-cyber-l`,
`holonight-dracula`, `holonight-alucard`, `holonight-frost`, `holonight-snow`, `holonight-canopy`, and
`holonight-glade`.
The selected scheme determines dark/light mode. Supported accents are `default`, `cyan`, `blue`, `violet`, and
`yellow`. Invalid canonical documents are rejected as a unit; live consumers retain their last known good state.

Scheme and accent changes reload automatically in running applications using the HoloNight platform theme,
including the application palette and dark/light color-scheme hint. Explicit application palette roles retain
Qt’s override precedence; roles inherited from the system palette continue to follow appearance changes.
Font and icon-theme hints also refresh live. The platform theme synchronizes its semantic icon renderer
before notifying Qt and clears process-local pixmaps on palette or icon-theme changes. Typography-only
and unchanged appearances do not trigger HoloNight's pixmap invalidation. Explicit application icon-theme
and palette overrides remain in control; applications can retain their own caches.

Icon lookup searches the configured themes, then standalone PNG, XPM, and SVG files in XDG
`pixmaps` directories and `/usr/share/pixmaps`. Applications can set their own search locations
with `QIcon::setFallbackSearchPaths()`. HoloNight also bundles a generic window icon under
`application-x-executable`. Applications can opt in to it when a named icon is missing:

```cpp
QIcon::fromTheme(appIconName, QIcon::fromTheme("application-x-executable"))
```

A missing name queried without an explicit fallback returns an empty icon.

Widget item selections use the existing 14% accent surface (20% on hover), an accent outline and a focus
outline for keyboard focus. Labels retain normal readable colors, including disabled labels. Item-view
palettes also cover Dolphin's container, graphics view and graphics scene; editor and menu selections keep
their solid highlight. Folder artwork and authored SVG previews are unchanged.

Dolphin can inject KDE's icon engine and application palette after platform-theme startup. In that path,
ordinary icons can retain KDE's accent while folder previews use HoloNight's accent. The Qt refresh fix
does not override those application choices. See [native verification and remaining limitation](DEVELOPMENT.md#dolphin-selection-and-icon-refresh).

The supported environment override is:

```bash
HOLONIGHT_APPEARANCE_FILE=/path/to/appearance.toml
```

The same loaded values are exposed to QML through the `HolonightTheme` singleton:

```qml
import Holonight.Core

Item {
    property string iconTheme: HolonightTheme.iconTheme
    property string uiFont: HolonightTheme.uiFont
    property int bodySize: HolonightTheme.bodySize
    property int captionSize: HolonightTheme.captionSize
}
```

Reusable application composites are exported from `Holonight.Controls`. See the
[shared controls usage guide](docs/shared-controls-usage-guide.md) for selection, composition, sizing, keyboard,
icon actions and menus, elided-title tooltips, and separator patterns.

## Development

```bash
# Configure, build, and test
task build
task test

# Full pre-commit checklist (build + clang-tidy + tests)
task check

# Qt Quick visual demo
task demo
task demo -- --theme=holonight-day

# Qt Widgets gallery (also opens from the Qt Quick demo)
task demo:widgets
task demo:widgets -- --theme=holonight-light
```

The `BUILD_DEMO` option builds and installs both `holonight_demo` (Qt Quick)
and `holonight_widgets_demo` (Qt Widgets) into `bin`. Run either executable with
`--theme <scheme>` or `-t <scheme>` for an isolated temporary theme configuration.
The Quick demo retains its standard application window example and can launch
the sibling Widgets executable independently, forwarding the selected theme.

The Widgets gallery covers Input, Text, Navigation, Feedback, and Containers
with standard Qt controls, menus, a toolbar, a status bar, and a dock panel.
Its status bar displays the active style so fallback styling is visible.
It discovers plugins from the build tree or its installed prefix and defaults
`QT_QPA_PLATFORMTHEME` to `holonight` only when unset. Explicit platform-theme,
`QT_STYLE_OVERRIDE`, and Qt `-style` choices are honored; for example:
`task demo:widgets -- -style Fusion`.

Manual equivalents:

```bash
cmake -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTS=ON
cmake --build build/dev -j$(nproc)
QT_QPA_PLATFORM=offscreen ctest --test-dir build/dev --output-on-failure
```

Application content headings are controlled by each application; native window titles remain available in all modes.

## Architecture

- **All colors** originate in `palette/holonight/palette.h` (`tokensForScheme(ThemeSchemeKind)` → `buildPalette()`). Change colors there, nowhere else.
- **Appearance** is validated by `HoloNight::Config`, projected once per consumer, and published atomically.
- **QML module URIs** are `Holonight` for styled Qt Quick Controls, `Holonight.Core` for design-system primitives,
  and `Holonight.Controls` for reusable composites.
- **Platform theme** reads configured icon theme, fallback icon theme, UI font, fixed font, and base font size. Defaults are HoloNight/Papirus icons, Inter UI font, JetBrains Mono fixed font, and 10pt body size.
- **Tests** compile plugin sources directly into the test binary — no installed plugins required, `QT_QPA_PLATFORM=offscreen` is sufficient.
- **Naming**: class names carry three i's (`HoloniightStyle`, `HoloniightTheme`) — intentional.

## License

GPL-3.0-or-later — see [LICENSE](LICENSE).

## Inspiration

The implementation is independently authored. Selected base color values and visual direction reference established
palettes, while HoloNight adds and adjusts roles for its own semantic and accessibility requirements.

## Credits

- [Catppuccin](https://github.com/catppuccin/catppuccin)
- [Tokyo Night](https://github.com/enkia/tokyo-night-vscode-theme) (Apache-2.0)
- [Dracula](https://github.com/dracula/dracula-theme)
- [Nord](https://github.com/nordtheme/nord)
- [Everforest](https://github.com/sainnhe/everforest)

## Quick Controls application defaults

The demo and controls gallery use namespaced runtime Controls with an embedded HoloNight default. Explicit style
overrides remain supported. Follow the [selection and deployment guide](docs/automatic-quick-controls-style-selection.md)
when adopting the shared library in another application.

File-oriented composites are documented in the [shared file controls guide](docs/shared-file-ui-controls.md)
and demonstrated on the gallery’s Lists & Selection page.

## Local push CI rehearsal

See [DEVELOPMENT.md](DEVELOPMENT.md) for current native and container commands.
