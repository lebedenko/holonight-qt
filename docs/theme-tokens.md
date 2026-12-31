# HoloNight Theme Tokens

The palette layer is the canonical source for resolved theme values. `Holonight::tokensForScheme(ThemeSchemeKind)` returns one of the built-in concrete schemes; all Qt palettes, widgets, QML controls, platform theme colors, and generated KDE color-scheme values should consume roles from `Holonight::ColorTokens`.

## Variant Status

| Variant | Status | Dark | Light | Notes |
| --- | --- | --- | --- | --- |
| HoloNight Dark / Light | Implemented | Yes | Yes | Default HoloNight schemes selected by legacy mode fallback. |
| HoloNight Mocha / Latte | Implemented | Yes | Yes | Catppuccin-based schemes selected by explicit scheme ID. |
| HoloNight Storm / Day | Implemented | Yes | Yes | Bundled Tokyo Night inspired compatibility schemes. |
| HoloNight Ember / Sol | Implemented | Yes | Yes | Gruvbox-based high contrast schemes. |
| HoloNight Cyber D / L | Implemented | Yes | Yes | Cyberpunk-inspired neon schemes from palette.cpp. |
| HoloNight Dracula / Alucard | Implemented | Yes | Yes | Official Dracula OSS base palettes by Zeno Rocha / draculatheme.com (MIT License), with documented HoloNight semantic derivations. |
| HoloNight Frost / Snow | Implemented | Yes | Yes | Nord Polar Night/Snow Storm foundations, Frost interactions, and Aurora status hues (MIT License). |
| HoloNight Canopy / Glade | Implemented | Yes | Yes | Everforest medium dark/light palettes (MIT License). |
| Eclipse | Planned | Planned | No | Lower-chroma dark variant. Not parsed or exported yet. |
| Neon | Planned | Planned | No | Higher-accent dark variant. Not parsed or exported yet. |

Current scheme IDs are `holonight-dark`, `holonight-light`, `holonight-mocha`, `holonight-latte`,
`holonight-storm`, `holonight-day`, `holonight-ember`, `holonight-sol`, `holonight-cyber-d`, `holonight-cyber-l`,
`holonight-dracula`, `holonight-alucard`, `holonight-frost`, `holonight-snow`, `holonight-canopy`, and
`holonight-glade`.
All current scheme IDs resolve to distinct built-in token sets.

## Resolution and migration

The [umbrella theme usage](https://github.com/lebedenko/holonight/blob/main/docs/design/theme-usage.md) contract defines target behavior.
[Native schemes](../palette/palette.cpp) and the [resolver](../src/theme/themeresolver.cpp)
finalize the same roles after choosing the accent. `primary`, `textAccent` and
`selectionIndicator` share its RGB. Quiet selection uses 14% alpha and 20% on hover.
Quick rows and visual choices use the same tints and add 24% on press.
Their six-pixel inward glow uses the resolved accent. Selected text, metadata
and semantic icons use `textPrimary`, with a contrast-safe black or white
fallback where needed. Explicit Highlight and HighlightedText override the
corresponding roles with their exact alpha. A transparent Highlight also
suppresses the glow. Solid selection and editor selections use `onPrimary`.
An explicit accent also sets `borderActive` and the accent glows. Keyboard focus
keeps the scheme's `borderFocus` and `focusRing`, including alpha.

Use one `onPrimary` for rest, hover and press. The provider retains the scheme
foreground when it reaches 4.5:1 on the base accent, otherwise it chooses the
higher-contrast black or white. After accent resolution, derive `primaryHover` and
`primaryPressed` from `primary`. Neutral buttons start at `surfaceRaised`.
Adjust OKLCH lightness by +2.5 and −5 points respectively, reversing direction
for contrast or lightness limits. Reduce chroma at fixed hue to fit sRGB.
Check contrast after rounding. Keep surface and elevation roles independent.
Explicit Quick button palette overrides retain their existing RGBA blending rules.

HoloNight Dark uses `#3A81F2` for the default blue. Its hover and pressed
fills are `#4289FB` and `#4D92FF`. The pressed fill brightens because a darker
fill would fall below 4.5:1 with `#081018` text. Violet, red, green and
yellow use higher chroma in the Dark accent, status and terminal roles.
The [Dark role table](theme-colors-usage.md) lists the exact values.

## Structural surfaces

The following values are explicit HoloNight tokens. Catppuccin, Tokyo Night,
Gruvbox, Dracula, Nord and Everforest shades are adapted where upstream steps
would make neighboring layers too similar or too far apart. Backgrounds keep
their original RGB. Hover, workspace, status and selection colors have separate
roles even when their values coincide with a surface.

| Scheme | Background | Surface | Elevated | Raised |
|---|---|---|---|---|
| Dark | `#0C1118` | `#131A24` | `#18212D` | `#1E2836` |
| Light | `#E7EEF5` | `#F0F4F9` | `#F7FAFD` | `#FFFFFF` |
| Mocha | `#11111B` | `#181825` | `#1E1E2E` | `#252638` |
| Latte | `#EFF1F5` | `#E4E7ED` | `#D8DCE6` | `#CED2DE` |
| Storm | `#10131F` | `#161925` | `#1E1F2A` | `#212538` |
| Day | `#E9EEF5` | `#F1F4F9` | `#F8FAFD` | `#FFFFFF` |
| Ember | `#1D2021` | `#282828` | `#35312F` | `#423B37` |
| Sol | `#F9F5D7` | `#F5EBC1` | `#EFDFB6` | `#E4D3B0` |
| Cyber D | `#080B12` | `#0D1119` | `#131821` | `#181E2D` |
| Cyber L | `#EAF0F7` | `#F2F5FB` | `#F8FAFD` | `#FFFFFF` |
| Dracula | `#21222C` | `#282A36` | `#303342` | `#393C4D` |
| Alucard | `#FFFFFF` | `#FCF8E8` | `#F5F0DC` | `#EDE7CE` |
| Frost | `#2E3440` | `#373E4E` | `#40495B` | `#495367` |
| Snow | `#ECEFF4` | `#E4E8EF` | `#DAE0EB` | `#D1D8E4` |
| Canopy | `#2D353B` | `#343F44` | `#3D484D` | `#465157` |
| Glade | `#FDF6E3` | `#F3EFD8` | `#E9E5CF` | `#E0DCC7` |

## Canonical Roles

Surface roles:

| Token | Meaning |
| --- | --- |
| `background` | Main window/background plane. Maps to `QPalette::Window`. |
| `surface` | Base views, editor fields, and recessed control interiors. Maps to `QPalette::Base`. |
| `surfaceElevated` | Cards, alternate rows, and elevated containers. Maps to `QPalette::AlternateBase`. |
| `surfaceRaised` | Buttons, panels, menus, and popovers. Maps to `QPalette::Button`. |
| `surfaceHover` | Filled hover-state surface. |
| `surfaceSelected` | Quiet accent tint, currently used even on rows pending migration. |
| `surfaceSelectedHover` | Hover state layered into an already selected surface. |
| `surfaceInverse` | Tooltip and complementary inverse surface. Maps to `QPalette::ToolTipBase`. |

Text roles:

| Token | Meaning |
| --- | --- |
| `textPrimary` | Normal text/icons. |
| `textSecondary` | Secondary readable text. |
| `textMuted` | Placeholder and inactive text. |
| `textDisabled` | Disabled text; WCAG inactive-component exemptions apply. |
| `textInverse` | Text on `surfaceInverse`. |
| `textAccent` | Accent-colored text and icons on canonical surfaces. Tracks the selected primary accent. |

Border roles:

| Token | Meaning |
| --- | --- |
| `borderSubtle` | Low-emphasis hairlines and decorative dividers. |
| `borderPassive` | Passive frames, separators, and inactive control borders. |
| `borderStrong` | Strong neutral border. |
| `borderHover` | Semi-transparent hover-state border overlay. |
| `borderActive` | Current, selected, or active border. |
| `borderFocus`, `focusRing` | Keyboard focus only. |
| `borderUrgent` | Error, destructive, or urgent border. |
| `selectionIndicator` | High-emphasis selected edge, outline, or check indicator. |

Accent/status roles:

| Token | Meaning |
| --- | --- |
| `onPrimary` | Foreground on solid primary fills. |
| `primary` | Primary actions, solid selection and links. Storm uses calmer blue `#7aa2f7`. |
| `accentCyan` | Named cyan family. Resolve keyboard focus through scheme focus roles. |
| `accentBlue`, `accentViolet`, `accentYellow` | Secondary accent families. |
| `brandForeground` | Contrast-safe HoloNight brand text, independent of the selected primary accent. |
| `error`, `warning`, `success` | Semantic status colors. |

Overlay, radius, metric, and ANSI roles:

| Token group | Meaning |
| --- | --- |
| `glowCyanSoft`, `glowBlueSoft`, `glowVioletSoft` | Soft effect overlays. |
| `scrim`, `glassTint`, `hoverOverlay`, `pressedOverlay`, `disabledOverlay` | State and composition overlays with intentional alpha. |
| `borderWidth`, `focusBorderWidth`, `separatorWidth`, `controlHeight`, `controlPadding` | Shared control metrics. |
| `HnMetrics.appTitleIconSize`, `appTitleIconSpacing`, `appTitleTextSpacing` | Shared application-title icon and spacing metrics. |
| `HnMetrics.headerHeight` | Canonical 56-pixel application header-region height. |
| `ansiBlack` through `ansiBrightWhite` | Semantic ANSI terminal colors. |

## QPalette Mapping

Active and inactive color groups are intentionally identical for tiling-window-manager use. Disabled fill roles keep the same surfaces; disabled text/accent roles use canonical disabled/dimmed values.

| QPalette role | Token |
| --- | --- |
| `Window` | `background` |
| `Base` | `surface` |
| `AlternateBase` | `surfaceElevated` |
| `Button` | `surfaceRaised` |
| `ToolTipBase` | `surfaceInverse` |
| `WindowText`, `Text`, `ButtonText`, `BrightText` | `textPrimary` |
| `PlaceholderText` | `textMuted` |
| `ToolTipText` | `textInverse` |
| `Highlight`, `Link`, `Accent` (where supported) | Default to `primary`. Override independently. |
| `HighlightedText` | `onPrimary` |
| `LinkVisited` | `error` |
| `Mid`, `Dark`, `Shadow` | `borderPassive` |

## QML Liveness

Palette colors, overlays, radius tokens, metrics, and ANSI values are live-capable QML properties with a
`paletteChanged` notifier. `HoloniightPalette` watches the resolved theme configuration path and its containing
directory, reloads when the configuration changes or appears, and emits the notifier when the resolved tokens
change. Applications may also call `HoloniightPalette.reload()` explicitly.

Startup-only platform integration values remain on `HolonightTheme` as constants: icon theme names, font family names, base font size, scale factor, and derived font sizes.

## Configuration Precedence

Current implemented precedence is:

1. Canonical defaults owned by `HoloNight::Config`.
2. The versioned TOML document selected by `HOLONIGHT_APPEARANCE_FILE`, or
   `~/.config/holonight/appearance.toml` by default.

Appearance scheme is configured with `theme.scheme` and determines dark/light mode.
Supported values are `holonight-dark`, `holonight-light`, `holonight-mocha`, `holonight-latte`,
`holonight-storm`, `holonight-day`, `holonight-ember`, `holonight-sol`, `holonight-cyber-d`, `holonight-cyber-l`,
`holonight-dracula`, `holonight-alucard`, `holonight-frost`, `holonight-snow`, `holonight-canopy`, and
`holonight-glade`.
`theme.accent` supports `default`, `cyan`, `blue`, `violet`, and `yellow`. The provider validates and normalizes the
complete document before Qt publishes it.

Path override:

```bash
HOLONIGHT_APPEARANCE_FILE=/path/to/appearance.toml
```

Generated KDE schemes are `data/holonight-dark.colors` (`HoloNight Dark`),
`data/holonight-light.colors` (`HoloNight Light`), `data/holonight-mocha.colors` (`HoloNight Mocha`),
`data/holonight-latte.colors` (`HoloNight Latte`), `data/holonight-storm.colors` (`HoloNight Storm`),
`data/holonight-day.colors` (`HoloNight Day`), `data/holonight-ember.colors` (`HoloNight Ember`),
`data/holonight-sol.colors` (`HoloNight Sol`), `data/holonight-cyber-d.colors` (`HoloNight Cyber D`),
`data/holonight-cyber-l.colors` (`HoloNight Cyber L`), `data/holonight-dracula.colors` (`HoloNight Dracula`),
`data/holonight-alucard.colors` (`HoloNight Alucard`), `data/holonight-frost.colors` (`HoloNight Frost`),
`data/holonight-snow.colors` (`HoloNight Snow`), `data/holonight-canopy.colors` (`HoloNight Canopy`), and
`data/holonight-glade.colors` (`HoloNight Glade`).

### Nord and Everforest palette mapping

Frost and Snow follow the [official Nord palette](https://www.nordtheme.com/docs/colors-and-palettes/) (MIT):
Polar Night inspires Frost surfaces, Snow Storm informs Snow surfaces and neutral text, Frost supplies interaction
hues, and Aurora supplies status hues. Canopy and Glade use the medium dark/light `bg0`–`bg4`, foreground, grey,
and accent values from the [official Everforest palette](https://github.com/sainnhe/everforest/blob/master/palette.md)
([MIT license](https://github.com/sainnhe/everforest/blob/master/LICENSE)).

| Scheme | background | surface | elevated | raised | text | primary | error | warning | success |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Frost | `#2E3440` | `#373E4E` | `#40495B` | `#495367` | `#ECEFF4` | `#88C0D0` | `#E49399` | `#EBCB8B` | `#A3BE8C` |
| Snow | `#ECEFF4` | `#E4E8EF` | `#DAE0EB` | `#D1D8E4` | `#2E3440` | `#3F5F85` | `#9B3C45` | `#705A0C` | `#35683A` |
| Canopy | `#2D353B` | `#343F44` | `#3D484D` | `#465157` | `#D3C6AA` | `#A7C080` | `#E67E80` | `#DBBC7F` | `#A7C080` |
| Glade | `#FDF6E3` | `#F3EFD8` | `#E9E5CF` | `#E0DCC7` | `#4F5B63` | `#35683A` | `#9B3C45` | `#8A4D18` | `#35683A` |

Roles without upstream equivalents are committed static derivations: extra surface levels follow the upstream
neutral ramps; hover/pressed, workspace, overlay, glow, and ANSI-bright roles preserve family hue relationships.
For Snow and Glade, text, interactive, status, and brand colors are darkened toward the upstream foreground until
text roles meet 4.5:1 and interactive borders meet 3:1 on canonical surfaces. The structural shades are fixed at design time.

### Dracula palette mapping

Dracula and Alucard use the official OSS palette values for background, foreground, comment/muted text, current-line
or selection surfaces, cyan, green, orange, pink, purple, red, and yellow. HoloNight roles without a direct Dracula
equivalent are derived: layered surfaces, hover and pressed colors, borders, focus/glow alpha variants, overlays,
workspace states, blue accents, and ANSI bright colors. Dracula blue derives from the official Comment color, while
Alucard blue preserves the same muted blue relationship. These derivations preserve the official palette's
hue relationships while meeting the contrast and interaction requirements of the shared HoloNight token model.

Future shared config will use `~/.config/holonight/config.toml`, but TOML parsing is not implemented in this pass and no new dependency is introduced.

Planned TOML shape:

```toml
[theme]
variant = "Storm"
mode = "dark"

[icons]
theme = "HoloNight"
fallback = "Papirus"

[fonts]
ui = "Inter"
fixed = "JetBrains Mono"
base_size = 10

[metrics]
scale_factor = 1.0
```
