# HoloNight Color Usage Guide

This Qt reference describes current defaults and bindings. See [umbrella theme usage](https://github.com/lebedenko/holonight/blob/main/docs/design/theme-usage.md)
for required interaction states, examples and acceptance, and [theme tokens](theme-tokens.md) for resolution.

The canonical implementation is `Holonight::ColorTokens` in `palette/holonight/palette.h`. QML applications use
the live `HoloniightPalette` singleton. The values below are the resolved values of the default
`holonight-dark` scheme.

## Core rules

Use the live palette for QML and the installed style for Widgets. The tables below describe
the base scheme before accent or explicit palette overrides.

The tables list RGB and alpha separately. Qt reads eight-digit color strings as `#AARRGGBB`,
with alpha first. In palette definitions, use `colorWithAlpha(tok.borderFocus, 0x55)` or
`QColor::setAlpha()` to apply opacity explicitly.

## Default scheme token reference

### Surfaces

| Token | Default | Use for | Avoid using for |
| --- | --- | --- | --- |
| `background` | `#0C1118` | Application canvas and main window background | Cards, fields, or buttons |
| `surface` | `#131A24` | Views, editors, input interiors, recessed content | Floating popups |
| `surfaceElevated` | `#18212D` | Cards, alternate rows, elevated content groups | Primary actions |
| `surfaceRaised` | `#1E2836` | Buttons, toolbars, panels, menus, popovers | Page background |
| `surfaceHover` | `#253243` | Opaque hover fill where an overlay is unsuitable | Selected or focused state |
| `surfaceSelected` | `#3A81F2`, alpha `0x24` | Quiet card and thumbnail selection | Filled primary actions |
| `surfaceSelectedHover` | `#3A81F2`, alpha `0x33` | Hovered state for a quiet selected surface | Unselected hover state |
| `surfaceInverse` | `#F3F6FA` | Tooltips and deliberately inverse surfaces | General light panels |

### Text and content

| Token | Default | Use for |
| --- | --- | --- |
| `textPrimary` | `#E7EDF5` | Titles, body text, primary labels, normal monochrome icons |
| `textSecondary` | `#C5D0DE` | Supporting labels, metadata, descriptions |
| `textMuted` | `#8D99AD` | Placeholder text and inactive but still meaningful content |
| `textDisabled` | `#5B6678` | Unavailable actions and disabled fields |
| `textInverse` | `#0F141C` | Text and icons on `surfaceInverse` |
| `textAccent` | `#3A81F2` | Accent-colored headings, labels, and monochrome icons |

### Primary action and selection

| Token | Default | Use for |
| --- | --- | --- |
| `primary` | `#3A81F2` | Selection fill, active selection border, links, primary action fill |
| `primaryHover` | `#4289FB` | Hovered primary action |
| `primaryPressed` | `#4D92FF` | Pressed primary action |
| `onPrimary` | `#081018` | Text and icons placed on a primary fill |

Text selection in TextField, TextArea, SpinBox, HnSearchField, and HnTextArea uses the opaque
`primary` background with `onPrimary` selected text, matching HnIconComboBox. The input style does not
reduce selection opacity. Application or control `QPalette::Highlight` and `QPalette::HighlightedText`
overrides are preserved with their exact alpha, including transparent highlights and disabled-group colors.
Composites seed their own appearance palette; override the underlying editor palette when needed.
List and dropdown rows pair `primary`, `primaryHover` and `primaryPressed` with `onPrimary`.
Bind custom slot text to the row’s `contentForeground` or `secondaryForeground`.

### Borders and focus

| Token | Default | Use for |
| --- | --- | --- |
| `borderSubtle` | `#263241` | Hairlines, decorative dividers, low-emphasis grouping |
| `borderPassive` | `#36465A` | Normal control and frame borders, separators |
| `borderStrong` | `#53677F` | High-emphasis neutral boundaries |
| `borderHover` | `#56D7FF`, alpha `0x55` | Hover border overlay |
| `borderFocus` | `#56D7FF` | Keyboard focus border |
| `borderActive` | `#3A81F2` | Current, selected, or active border |
| `borderUrgent` | `#FF526F` | Invalid, destructive, critical, or urgent border |
| `selectionIndicator` | `#3A81F2` | High-emphasis selected edge, outline, or check indicator |

### Overlays and effects

| Token | Default | Alpha | Use for |
| --- | --- | ---: | --- |
| `glowCyanSoft` | `#56D7FF` | `0x33` (20%) | Subtle cyan glow |
| `glowBlueSoft` | `#3A81F2` | `0x30` (19%) | Subtle primary-blue glow |
| `glowVioletSoft` | `#8A73FF` | `0x30` (19%) | Subtle special/tertiary glow |
| `scrim` | `#000000` | `0x88` (53%) | Blocking modal backdrop |
| `glassTint` | `#18212D` | `0xD8` (85%) | Translucent glass surface tint |
| `hoverOverlay` | `#56D7FF` | `0x12` (7%) | Hover layer over the current surface |
| `pressedOverlay` | `#56D7FF` | `0x22` (13%) | Pressed layer over the current surface |
| `disabledOverlay` | `#0C1118` | `0x80` (50%) | Optional disabled-state wash |
| `focusRing` | `#56D7FF` | 100% | Keyboard focus ring; matches the base `borderFocus` |
| `shadow` | `#000000` | 100% | Shadow base; set opacity and blur in the renderer |

### Status and accents

| Token | Default | Use for |
| --- | --- | --- |
| `error` | `#FF526F` | Error messages, destructive actions, failed status |
| `warning` | `#F8B83B` | Caution and warning status |
| `success` | `#50D66A` | Completion, confirmation, healthy status |
| `onError` | `#081018` | Text/icons on a filled error surface |
| `accentCyan` | `#56D7FF` | General neon/cyan accent |
| `accentBlue` | `#3A81F2` | Secondary blue accent; equal to `primary` in the default scheme |
| `accentViolet` | `#8A73FF` | Special, tertiary, or workspace distinction |
| `brandForeground` | `#907FFF` | Brand text with at least 4.5:1 contrast on all four surfaces |
| `accentYellow` | `#F8B83B` | Warm attention accent; equal to `warning` in the default scheme |

### Workspace fills

| Token | Default | Use for |
| --- | --- | --- |
| `workspaceOccupied` | `#18212D` | Occupied or urgent workspace pill background |
| `workspaceActive` | `#202B39` | Active workspace pill background |

### ANSI terminal palette

| Token | Default | Token | Default |
| --- | --- | --- | --- |
| `ansiBlack` | `#1A222D` | `ansiBrightBlack` | `#4B5B70` |
| `ansiRed` | `#E94E6A` | `ansiBrightRed` | `#FF7790` |
| `ansiGreen` | `#4AD572` | `ansiBrightGreen` | `#78F593` |
| `ansiYellow` | `#F3B538` | `ansiBrightYellow` | `#FFD066` |
| `ansiBlue` | `#3A81F2` | `ansiBrightBlue` | `#67A4FF` |
| `ansiMagenta` | `#9671FF` | `ansiBrightMagenta` | `#B594FF` |
| `ansiCyan` | `#56D7FF` | `ansiBrightCyan` | `#8EE8FF` |
| `ansiWhite` | `#DCE6F2` | `ansiBrightWhite` | `#FFFFFF` |

Terminal integrations should preserve the normal/bright distinction. `ansi0` through `ansi15` are deprecated
aliases for these named tokens.

## Shared non-color metrics

The palette also exposes a small set of cross-control metrics:

| Token | Default | Use |
| --- | ---: | --- |
| `borderWidth` | `1` | Normal border |
| `focusBorderWidth` | `1` | Keyboard focus ring |
| `separatorWidth` | `1` | Divider or separator |
| `controlHeight` | `32` | Standard compact control height |
| `controlPadding` | `6` | Base internal control padding |

## Component recipes

| Component/state | Fill | Content | Border/layer |
| --- | --- | --- | --- |
| Application page | `background` | `textPrimary` | None or `borderSubtle` dividers |
| Content view/editor | `surface` | `textPrimary` | `borderPassive` |
| Card | `surfaceElevated` | `textPrimary` / `textSecondary` | `borderPassive` |
| Neutral button | `surfaceRaised` | `textPrimary` | `borderPassive` |
| Neutral button hover | Existing fill | `textPrimary` | `hoverOverlay` and/or `borderHover` |
| Neutral button pressed | Existing fill | `textPrimary` | `pressedOverlay` |
| Icon-only action, idle | Transparent | `textSecondary` | None |
| Icon-only action, hover / pressed | `surfaceHover` / `surface` | `textSecondary` / `primary` | Focus border when focused |
| Primary button | `primary` | `onPrimary` | `borderActive` if a border is needed |
| Card or thumbnail | `surfaceSelected` | `textPrimary` | Optional `selectionIndicator` |
| Card or thumbnail hover | `surfaceSelectedHover` | `textPrimary` | Optional `selectionIndicator` |
| Selected list or dropdown row | `primary` | `onPrimary` | Separate `borderFocus` ring with foreground edge |
| Text field | `surface` | `textPrimary`; placeholder `textMuted` | `borderPassive` |
| Focused field | `surface` | `textPrimary` | `borderFocus`, `focusBorderWidth` |
| Invalid field | `surface` | `textPrimary` | `borderUrgent`; message `error` |
| Menu/popover | `surfaceRaised` | `textPrimary` | `borderPassive` |
| Menu item, highlighted | `primary` | `onPrimary` for text and icons | None |
| Tooltip | `surfaceInverse` | `textInverse` | Usually none or `borderStrong` |
| Disabled control | Existing fill | `textDisabled` | Optional `disabledOverlay` |
| Modal backdrop | Existing application | Existing content | `scrim` above the application |

See [shared controls](shared-controls-usage-guide.md) for HnIcon state mapping and delegate composition.

## Using the palette

### QML with the canonical HoloNight modules

Prefer live bindings so scheme reloads propagate:

```qml
import QtQuick
import Holonight.Core
import Holonight.Controls

HnSurfaceFrame {
    surfaceRole: HnSurfaceRole.Card
    fillColor: HoloniightPalette.surfaceElevated
    borderColor: HoloniightPalette.borderPassive
    borderWidth: HnMetrics.borderWidth

    Text {
        text: qsTr("Connection settings")
        color: HoloniightPalette.textPrimary
    }
}
```

`HoloniightPalette` watches the resolved theme configuration and can also be refreshed explicitly with
`HoloniightPalette.reload()`. Bind to its properties instead of assigning resolved colors once in JavaScript.

### Qt/C++

Use the selected scheme's `ColorTokens` when code needs a semantic color directly:

```cpp
const Holonight::ColorTokens colors =
    Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDark);

painter.fillRect(contentRect, colors.surface);
painter.setPen(QPen{colors.borderPassive, colors.borderWidth});
```

For ordinary widgets, prefer the installed HoloNight style and its `QPalette`; this avoids duplicating control
state logic. The main `QPalette` mappings are:

| Qt role | HoloNight token |
| --- | --- |
| `Window` | `background` |
| `Base` | `surface` |
| `AlternateBase` | `surfaceElevated` |
| `Button` | `surfaceRaised` |
| `ToolTipBase` | `surfaceInverse` |
| `WindowText`, `Text`, `ButtonText` | `textPrimary` |
| `PlaceholderText` | `textMuted` |
| `ToolTipText` | `textInverse` |
| `Highlight`, `Link` | `primary` |
| `HighlightedText` | `onPrimary` |

### Other UI toolkits and web applications

Use the [Qt role mappings](theme-tokens.md) when comparing adapter output.
The umbrella contract governs toolkit-independent design.

## Review checklist

Check the umbrella acceptance criteria against the effective palette, including
explicit overrides. Use `primaryHover` and `primaryPressed` with the same
`onPrimary` as rest. All built-in pairs reach 4.5:1. Use the scheme focus roles
even on an accent-filled control. Honor the effective `Highlight` and
`HighlightedText` pair for custom palettes, including transparent values.
An explicit `Accent` does not replace either selection role.
