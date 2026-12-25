# Qt Widgets style roadmap

Proposed · 2026-12-25 · [Okular findings and reproducer](okular-widget-style-bug.md)

Start with the reproducible editor defect. Keep later visual refinements in
separate changes so they can be evaluated across applications. Use the
existing Widgets style, palette tokens and inherited font. Keep Qt Quick,
application layouts and icon assets outside this work.

## P0 — Restore editable combo box geometry and focus

- Add a regression using a real editable QComboBox at its size hint. Measure
  the child editor and render focused and unfocused states. Existing minimum
  height and drawing checks cannot detect a clipped value.
- Compute the size hint, edit field and arrow from consistent metrics. Reserve
  text advance, caret, margins and arrow space once. Honor frameless embedded
  editors and let the parent own the outline.
- Accept when “Fit Width” remains fully visible at either caret position with
  one focus ring. Test standalone framed and frameless line edits, noneditable
  combos, spin boxes, icons and right-to-left layout for regressions.

## P1 — Align toolbar controls and menu behavior

1. Compare size hints with actual content rectangles for line edits, push
   buttons, tool buttons and spin boxes. Share existing metric helpers where
   possible. Use font metrics for minimum size. Check page number and zoom
   fields side by side. Review checkboxes, radio buttons and tabs only where
   a measured mismatch remains.
2. Give split buttons distinct main and menu rectangles for label painting,
   hit testing, hover and press. Mirror them in right-to-left layouts. Verify
   that a click on the arrow opens the menu without triggering the main action.
3. Trace menu and toolbar painting through the proxy style. Avoid duplicate
   separators and highlight overpainting. Evaluate showing mnemonics on Alt
   or keyboard navigation while preserving shortcuts and accessibility settings.

For gallery experiments, start with a 32 logical pixel standard control,
28–30 compact controls, a 40 toolbar, a 32 menu bar, 8 horizontal input padding,
12 button padding, 4 item spacing and a 24 arrow area. Compare 18 and 20 icons
against the current 16. Treat these as trial values. Allow larger fonts to
increase the minimum sizes and avoid applying display scaling twice.

## P2 — Review surfaces and states

- Compare the current background with the existing surface token for the
  toolbar. Try a subtle separator and raised checked state. Keep changes
  only when controls remain distinct in both light and dark themes.
- Compare enabled, disabled, hover, pressed, checked and keyboard focus states
  for labels, arrows and icons. Check disabled color handling before adjusting
  contrast. Avoid dimming an already disabled icon a second time.
- Verify focus cues remain visible on flat auto-raise buttons. Review existing
  tests for intentionally transparent panels before changing their behavior.

## P3 — Keep regression coverage representative

Add a composed Widgets toolbar fixture with editable zoom, page navigation,
a split button, an ordinary action and a checked tool. Pair geometry and
interaction assertions with focused crops for visual review. Keep the P0
regression in the first fix.

| Local check | Acceptance |
| --- | --- |
| Offscreen at 100%, 125%, 150% and 200% | No clipping, overlapping labels or duplicate outlines at normal and enlarged font sizes |
| Okular welcome screen and open PDF | Readable zoom value, distinct enabled and disabled actions, usable dropdown targets |
| Dolphin and Kate | Navigation buttons, menus, tabs and keyboard shortcuts remain usable |
| KDE settings dialogs and Widgets demo | Form controls align, larger text fits, focus stays visible |

Run relevant style tests first, then the local Widgets suite and application
checks for each affected change. Record the Qt version, theme, font, scale
and before/after crops with each visual review.
