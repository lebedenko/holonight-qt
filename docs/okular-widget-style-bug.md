# Okular exposes clipping and duplicate borders in editable Qt Widgets controls

Editable combo fixed · 2026-12-25 · [P0 resolution](qt-widgets-style-roadmap.md#p0-complete--restore-editable-combo-box-geometry-and-focus)

## Impact and reproduction

Okular 26.12.0-1 on Arch Linux under HoloNight Hyprland shows a truncated
“Fit Width” value and two cyan outlines in the zoom selector. This affects
readability even with ample space on the toolbar. The defect reproduces in
a standard editable QComboBox without KDE or a PDF. It is separate from
[Qt Quick popup positioning](combobox-scaled-popup-geometry-bug.md).

1. Launch Okular with the HoloNight Qt Widgets style. Select Fit Width and
   focus the zoom editor. Clear the selection and move the caret to the end.
2. Compare the leading characters and focus ring with the unfocused control.
3. Repeat with this standalone probe using Qt 6.12.1, PySide6 and Inter 10 pt.
   Inspect the two cropped renders in the temporary directory it prints.

```sh
QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1.25 python - <<'PY'
from pathlib import Path
from tempfile import mkdtemp
from PySide6.QtWidgets import QApplication, QComboBox, QStyle, QStyleOptionFrame

app = QApplication([])
out = Path(mkdtemp())
print(out)
for name in ("holonight", "Fusion"):
    style = app.setStyle(name)
    assert style is not None
    box = QComboBox()
    box.setEditable(True)
    box.addItem("Fit Width")
    box.setFixedSize(box.sizeHint())
    box.show()
    box.setFocus()
    app.processEvents()
    edit = box.lineEdit()
    edit.deselect()
    edit.setCursorPosition(len(edit.text()))
    opt = QStyleOptionFrame()
    edit.initStyleOption(opt)
    rect = style.subElementRect(QStyle.SubElement.SE_LineEditContents, opt, edit)
    print(name, box.size(), edit.width(), edit.hasFrame(), rect.width(),
          edit.fontMetrics().horizontalAdvance(edit.text()))
    box.grab().save(str(out / (name + ".png")))
    box.close()
PY
```

## Fix and verification

The editable combo now reserves a 20-pixel arrow and a 4-pixel inset on
each side of the edit field in logical coordinates. Its preferred width
also accounts for the line edit's internal margins, caret and text rounding.
Qt can cache the empty size hint when installing the editor, so that hint
includes one additional average character. For models populated later,
use Qt's `AdjustToContents` policy when the hint must follow changing text
or icons. The frameless child uses the full field and leaves both panel
and frame painting to the combo. Standalone editors retain their insets.

The Qt 6.12.1 offscreen regression exercises Inter at 10 and 16 pt, both
directions and both caret positions, with and without icons. It passed
at 100%, 125%, 150% and 200%. At 125% under Xvfb, Okular displayed
“Fit Width” on the welcome screen and with a PDF open. Home and End
kept the full value visible inside one focus outline. Dolphin and Kate
also loaded the build-tree style for a toolbar review.

## Original measurements

Logical pixels from the installed style. Source reviewed at `7bc245f`.

| Style | Box | Editor width | Editor frame | Contents width | Text advance |
| --- | --- | ---: | --- | ---: | ---: |
| HoloNight | 77 × 32 | 54 | Off | 46 | 55 |
| Fusion | 79 × 24 | 56 | Off | 56 | 55 |

HoloNight leaves 9 fewer logical pixels than the text needs even before
accounting for the caret. At the preferred size the entire value should
remain readable, with one focus outline around the composite control.

## Original causes

In [holonightstyle.cpp](../src/style/holonightstyle.cpp), compare these paths.

- `CT_ComboBox` adds 20 pixels for the arrow and 8 for horizontal padding.
  Fusion supplies the edit field and arrow rectangles. The resulting editor
  is already narrower than the text in the probe.
- `SE_LineEditContents` insets every editor by another 4 pixels per side.
  Removing that inset alone still leaves a 54-pixel editor for 55 pixels of text.
- `CC_ComboBox` paints the outer frame. `PE_PanelLineEdit` paints a complete
  input panel even when the embedded editor is frameless. Check both panel
  and frame primitives when testing focus transitions.

## Other observations from the same toolbar

The standalone probe above covers only the editable combo box. The following
observations describe the original toolbar. Each links to its resolution.

- **Split buttons.** Text Selection and Yellow Highlighter have cramped arrows.
  A standalone menu button reserved 12 logical pixels for an 8-pixel chevron.
  `drawToolButtonImpl` draws the separator and passes the full option rectangle
  to `CE_ToolButtonLabel`. Check actual label bounds, hit targets and independent
  hover states before changing metrics.
  [P1](qt-widgets-style-roadmap.md#p1-complete--align-toolbar-controls-and-menu-behavior)
  aligned label and hover bounds with the separate action and menu targets.
- **Menu bar.** Mnemonics are visible at rest. The installed style returns 1
  for `SH_UnderlineShortcut`. Menu item painting delegates to Fusion after
  drawing a highlight. Check keyboard accessibility and the source of the
  bottom rule before changing either.
  [P1](qt-widgets-style-roadmap.md#p1-complete--align-toolbar-controls-and-menu-behavior)
  preserved the mnemonic policy and verified keyboard navigation.
  [P2](qt-widgets-style-roadmap.md#menu-bar-and-toolbar-acceptance)
  verified a single separator where the menu bar meets the toolbar.
- **Spacing and contrast.** Compare the page field, zoom control, tool buttons
  and Open Document button. Inspect toolbar separation, selected tools and
  disabled arrows with a PDF open as well as on the empty welcome screen.
  Disabled actions on the welcome screen are expected.
  [P1 sizing](qt-widgets-style-roadmap.md#p1-complete--align-toolbar-controls-and-menu-behavior)
  accounted for field insets and steppers.
  [P2](qt-widgets-style-roadmap.md#disabled-actions-and-checked-fills)
  distinguished checked tools and disabled labels and arrows while retaining
  the toolbar background and separator.

Okular controls welcome-page spacing, action labels and toolbar distribution.
Keep those outside the shared style fix. Icon artwork coverage belongs in
the icon theme repository.
