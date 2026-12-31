# Quick selection glow

The accepted Dark preview used a cyan glow on keyboard focus. The file picker
mockup gives the chosen thumbnail a blue glow. A keyboard candidate can move
without changing the choice, so the glow belongs to committed selection.
This replaces the solid row default in [Quick interactions](../theme-usage-interactions/DESIGN.md).

## Rendering

`RowBackground` paints the resolved accent at 14%, 20% on hover and 24% on
press. Three two-unit rounded strokes fade inward behind the content. Cards
and thumbnails retain their selection outlines. The keyboard ring remains
independent and uses the scheme focus color. Disabled items keep model
membership and suppress selection paint. Existing delegates can opt in to
the former keyboard glow with `focusGlow`.

`ControlPalette` resolves the row colors independently of primary buttons and
editor selection. It preserves explicit Highlight and HighlightedText alpha.
The normal text color is checked against the strongest tint across structural
surfaces. Where it fails 4.5:1, use the corresponding black or white foreground
for all three states. See the [control guide](../../shared-controls-usage-guide.md)
for explicit solid and quiet modes.

The standard combo and icon combo commit `currentIndex` and use
`highlightedIndex` for the keyboard ring. The portal picker inherits the
shared detail row. Files explicitly requests quiet selection for its icon grid.

## Acceptance

Check scheme and accent contrast, input and cancellation, recycled delegates,
palette overrides and clipped artwork at scales 1 and 1.25. Verify the
installed package with Holonight and Fusion, then review the gallery and
picker against the references. Widget selection and the color schemes retain
their existing contracts.
