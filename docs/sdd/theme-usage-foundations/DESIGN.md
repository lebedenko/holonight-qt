# Theme usage foundations

V1 gives the Qt provider ownership of elevation, focus and readable accent
pairs. See the [token table](../../theme-tokens.md) and the
[umbrella contract](https://github.com/lebedenko/holonight/blob/main/docs/design/theme-usage.md).

## Decisions

- Store four opaque shades per scheme. Keep the window background and hue
  family. Dark schemes, Light, Day and Cyber L lighten with elevation. Latte,
  Sol, Alucard, Snow and Glade darken. Test adjacent OKLab lightness changes
  on a 0–100 scale at 1.4–4.3 points with a maximum step ratio of 1.5.
  OKLab is only used in tests. A panel normally uses raised fill. The gallery
  explicitly uses base fill for its nested panel to demonstrate all four levels.
- Start from uncorrected scheme defaults so each accent can retain the original
  foreground independently. Finalize once after selecting native or explicit
  accent colors. Keep primary RGB and test the original foreground at 4.5:1.
  If it fails, use whichever of opaque black and white gives higher contrast.
  Keep this foreground for all states. For each failing companion fill, mix
  toward the higher-contrast endpoint in increasing 1/255 weights, rounding
  each sRGB channel before measuring WCAG contrast. Stop at the first passing
  color distinct from the base and other state.
- Derive text accent, selection indicator and 14% / 20% quiet selection tints
  together. Explicit accents also update the active border and existing glow
  colors. Keep focus colors and opacity independent of both accent and
  selection. Keep workspace and hover roles independent of structural shades.
- Apply explicit Qt palettes downstream of built-in correction. Control roles
  override inherited roles by group with exact alpha. Highlight pairs with
  HighlightedText. Accent remains separate. Quick, Widgets, semantic exports
  and generated KDE files consume the same provider values. Public APIs,
  packages and configuration stay unchanged. Delegate rendering, navigation,
  focus geometry, validation and Widget selection remain later milestones.

## Local evidence

Measurements use 16 schemes and five accent choices per scheme, evaluated
through ThemeResolver with 8-bit RGB output.

| Measure | Before | After |
| --- | ---: | ---: |
| Range of 48 adjacent lightness changes | 0.996–8.115 | 1.485–4.154 |
| Worst ratio of largest to smallest step | 6.895 | 1.366 |
| Schemes above ratio limit | 11 | 0 |
| Pairs below 4.5 at rest / hover / press | 15 / 27 / 15 | 0 / 0 / 0 |
| Minimum contrast across 240 pairs | 2.103 | 4.5001 |

Offscreen software renders in the ignored `build/v1/{before,after}` directories
use the Controls Gallery SurfaceHierarchyExample alongside a default panel,
primary buttons, keyboard focus, disabled controls, a menu and an open combo.
Compared all 16 rounded schemes at 1× and chamfered Dark and Latte at 1.5×.
The raised layer stays distinct while the final jump is softer in Mocha,
Latte, Ember and Sol. Storm's card separates more clearly from its panel.
Cyber L retains its structural ramp while selected text changes to black.

Sampled all four layers, default panel and three button fills in the 32
rounded captures. Every sampled RGB matched its corresponding resolver output.

Local verification used `task colors:generate` and 63 targeted native CTest
entries. These covered token and resolver tests, semantic export, Widgets,
Quick and Fusion, platform palettes, Qt 5 and all 16 KDE freshness checks.
All passed, including the isolated installed-package test rerun with local
D-Bus socket access. All 17 Quick palette entries also passed after extending
the live reload checks for popup visibility, selection and cursor position.
