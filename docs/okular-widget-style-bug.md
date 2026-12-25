# Okular exposes clipping and duplicate borders in editable Qt Widgets controls

Open · 2026-12-25 · [Remediation roadmap](qt-widgets-style-roadmap.md)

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

## Measured results

Logical pixels from the installed style. Source reviewed at `7bc245f`.

| Style | Box | Editor width | Editor frame | Contents width | Text advance |
| --- | --- | ---: | --- | ---: | ---: |
| HoloNight | 77 × 32 | 54 | Off | 46 | 55 |
| Fusion | 79 × 24 | 56 | Off | 56 | 55 |

HoloNight leaves 9 fewer logical pixels than the text needs even before
accounting for the caret. At the preferred size the entire value should
remain readable, with one focus outline around the composite control.

## Where to investigate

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

These are separate follow-up checks. The standalone probe above covers only
the editable combo box.

- **Split buttons.** Text Selection and Yellow Highlighter have cramped arrows.
  A standalone menu button reserved 12 logical pixels for an 8-pixel chevron.
  `drawToolButtonImpl` draws the separator and passes the full option rectangle
  to `CE_ToolButtonLabel`. Check actual label bounds, hit targets and independent
  hover states before changing metrics.
- **Menu bar.** Mnemonics are visible at rest. The installed style returns 1
  for `SH_UnderlineShortcut`. Menu item painting delegates to Fusion after
  drawing a highlight. Check keyboard accessibility and the source of the
  bottom rule before changing either.
- **Spacing and contrast.** Compare the page field, zoom control, tool buttons
  and Open Document button. Inspect toolbar separation, selected tools and
  disabled arrows with a PDF open as well as on the empty welcome screen.
  Disabled actions on the welcome screen are expected.

Okular controls welcome-page spacing, action labels and toolbar distribution.
Keep those outside the shared style fix. Icon artwork coverage belongs in
the icon theme repository.
