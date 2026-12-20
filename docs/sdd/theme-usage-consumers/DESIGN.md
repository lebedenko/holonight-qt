# P0.7 Qt Widgets compatibility review

**Decision for V3.3c** — Review complete. Keep production painting and the
quiet-selection tests unchanged. A subsequent implementation needs separate
approval. Start with standard list and tree rows whose complete foreground
and background the style owns. Keep grids, individual table cells and custom
scene painting on their current paths pending separate compatibility evidence.

## Method

The native staged style was loaded by Dolphin and PCManFM-Qt (Qt 6) under
Xvfb with disposable profiles, a private bus and a synthetic directory.
Process mappings confirmed the staged plugin. Keyboard input switched Dolphin
between icons, compact and details and opened inline rename. PCManFM-Qt
exercised multi-selection and location editing.

The offscreen fixture used QListView, QTreeView and QTableView with a common
model, alternating rows, enabled and disabled entries, multiple selections,
hover, current index, check states, an icon, a foreground override and a
delegate painting a colored swatch after the standard item. It included a
disabled list, line editor and combo view. Ignored umbrella build/v33 holds
the fixture and renders for 16 schemes plus four scale and four corner settings
on Dark, Light, Mocha and Latte. The geometry sweep checks existing behavior.
The Widget painter still uses its own tight radius. Native Wayland and
application-specific delegates beyond these samples remain manual checks.

## Ownership and findings

| Surface | Observed behavior and risk |
|---|---|
| Standard views | [Style polish](../../../src/style/holonightstyle.cpp#L350) sets the view and viewport palette. Item Highlight is a translucent selected surface. HighlightedText is normal text with a disabled override. Base and AlternateBase match. The control paints elevated stripes only on unselected alternate items. Multiselection retains a separate outline per item or cell. |
| Standard item painting | [CE_ItemViewItem](../../../src/style/holonightstyle.cpp#L993) calls the item panel once. PE_PanelItemViewRow intentionally paints nothing. A second translucent pass would darken or tint the fill. The panel changes fill on hover and replaces the selection outline with a one-unit focus outline. There is no independent contrasting inner edge on selection. |
| Palette overrides | A magenta Highlight set after polish survived palette readback and reached the check indicator. The panel remained quiet and the label kept the token foreground despite a red model brush. Polish writes roles directly. Neither a palette-only change nor a panel-only change can pair all these colors. |
| Content | The standard painter chooses primary, muted inactive or disabled text directly. Checks consume palette roles. Icons use normal or disabled mode with On for selection. A custom swatch painted afterward kept its own color. A solid fill can conceal application colors and semantic icons. |
| Dolphin | Details selected a wide row. Compact and icons selected smaller item regions. Places had a separate raised background. KItemListContainer ancestry propagates item roles to the graphics view, viewport and attached scene during polish. Scene items inherit independently. Dolphin owns geometry, content and rename. Its inline filename stem used the solid text pair and retained the extension outside selection. |
| PCManFM-Qt | Multi-selection painted quiet boxes around filenames with a distinct dotted current target. The location editor showed solid text selection. Filename geometry and custom content are application decisions. A global item palette change also reaches consumers of the panel primitive. |
| Editors and popup | A standalone line edit used solid primary Highlight. QTextEdit and QPlainTextEdit are excluded by usesItemSelection. A combo view inherited the quiet item pair. Check nested line editors separately because the ancestor walk can include an item view. |

Dark and Light active selected text measured **12.99:1** and **11.23:1**
respectively. These use the effective text roles (#e7edf5 and #1b2533) over
sampled composite interiors (#172639 and #cfddf1). The default item Highlight
alpha was 0.14 in both. These measurements cover ordinary active labels.
Muted inactive text, disabled controls, colored content and future solid
fills require separate checks. Focus remained visible on the synthetic list,
but a color substitution on a thin boundary is fragile at fractional scales.

## Regression gates and proposed next step

All 52 primitive and 27 complex tests passed. In
[test_style_drawprimitive.cpp](../../../tests/test_style_drawprimitive.cpp),
DrawSelection.SubtleSelectionIsPaintedOnceAndKeepsLabelsReadable checks both
primitive and delegate paths. ItemSelectionPaletteReachesDolphinGraphicsViewButNotEditor
checks the inherited scene pair and editor isolation. PanelItemViewRow_Selected
protects against a second fill. Preserve these guarantees for quiet surfaces.

1. Classify the view, selection behavior and painting owner before choosing a
   pair. Include row-selecting tables only after proving contiguous row
   coverage. Verify combo candidate and commitment separately.
2. Paint once. Couple the fill to text, check and icon states. Preserve explicit
   group-specific brushes, including transparent overrides, and application
   painting. Keep text selection, Accent and scene inheritance isolated.
3. Require 4.5:1 for normal selected labels at rest, hover and press for all
   16 schemes and five accents. Check inactive and disabled states independently.
   Show a contrasting keyboard edge without hiding selection or shifting layout.
4. Re-run both painting paths, alternating rows, multiselection, custom brushes,
   RTL checks, live changes and fractional scales. Compare Dolphin views, places,
   inline rename, PCManFM-Qt and combo popups before changing any expectations.
