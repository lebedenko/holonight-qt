# Qt Widgets style roadmap

Complete · 2026-12-27 · [Okular findings and reproducer](okular-widget-style-bug.md)

Keep visual refinements in separate changes so they can be evaluated
across applications. Use the existing Widgets style, palette tokens and
inherited font. Keep Qt Quick, application layouts and icon assets outside
this work.

## P0 complete — Restore editable combo box geometry and focus

- Add a regression using a real editable QComboBox at its size hint. Measure
  the child editor and render focused and unfocused states. Existing minimum
  height and drawing checks cannot detect a clipped value.
- Compute the size hint, edit field and arrow from consistent metrics. Reserve
  text advance, caret, margins and arrow space once. Honor frameless embedded
  editors and let the parent own the outline.
- Accept when “Fit Width” remains fully visible at either caret position with
  one focus ring. Test standalone framed and frameless line edits, noneditable
  combos, spin boxes, icons and right-to-left layout for regressions.

## P1 complete — Align toolbar controls and menu behavior

Line edits reserve their horizontal insets at the preferred size. Spin boxes
measure the frame and stepper column from the edit field. Ordinary push and
tool buttons already fit their labels at 10 and 16 pt.

Radio buttons painted the circle on the left even when Qt placed the click
target on the right. At the preferred width the label could overlap the
circle. At expanded widths the visible circle could fall outside the click
target. Painting now uses `SE_RadioButtonIndicator` and `SE_RadioButtonContents`
from the base style, which mirrors both with the click area. The existing
indicator metrics, circular drawing and colors are unchanged.

The real `QRadioButton` regression passed at preferred and expanded widths
in Dark and Light with Inter 10 and 16 pt, both layout directions and 100%,
125%, 150% and 200% scaling. It checks label visibility, indicator and label
clicks, and unchecked and checked rendering. Both Widgets style suites passed.
Reviewed the Widgets demo in both directions and KDE’s Proxy and Web Search
Keywords dialogs in isolated dark sessions at 100%. Both `task test` and
`task check` passed with 116 tests each.

Split buttons paint the label and pointer feedback inside the same mirrored
rectangles Qt uses for clicks. The main action and menu remain independent.

The [P4 comparison](performance-roadmap.md#p4--interaction) found no
Input → Feedback latency penalty after menu dismissal on either side of
the SVG change. Median process CPU rose slightly in both passes. Close
the dismissal investigation without changing the style.

Menu-bar painting is complete. In a Qt 6.12.1 main window, Fusion drew a
short rule under each idle `CE_MenuBarItem` and painted a square panel over
the rounded highlight. `CE_MenuBarEmptyArea` drew the full-width rule and
`CE_ToolBar` added a bright top edge. Neither `PE_PanelMenuBar` nor
`PE_PanelToolBar` ran in this layout. The empty-area pass now owns one
continuous separator. Only the adjoining toolbar edge is clipped. Item
labels still follow `SH_UnderlineShortcut`.

The offscreen menu-bar fixture passed in HoloNight Dark and Light at 100%,
125%, 150% and 200% with Inter 10 and 16 pt and both layout directions.
Coverage includes idle, hover, press, open, disabled and keyboard focus,
Alt and Alt+F, arrows, Escape, focus restoration and literal ampersands.
The Widgets suites and formatting checks passed. Reviewed the Widgets demo,
Okular, Dolphin (Ctrl+M) and Kate in isolated dark sessions at 100%.
Local before/after crops are in `build/menu/comparison.png` (10 pt, 100%,
dark then light, each pair starting with the original).

For gallery experiments, start with a 32 logical pixel standard control,
28–30 compact controls, a 40 toolbar, a 32 menu bar, 8 horizontal input padding,
12 button padding, 4 item spacing and a 24 arrow area. Compare 18 and 20 icons
against the current 16. Treat these as trial values. Allow larger fonts to
increase the minimum sizes and avoid applying display scaling twice.

### Keyboard focus on form controls

On Qt 6.12.1, Tab changed zero pixels on both checked and unchecked
radio buttons at all four scales. A checkbox at its preferred width lost
the outer side of its focus outline because the indicator touches the
widget boundary. Both controls now paint a two-pixel focus ring inside
the indicator with a contrasting inner edge. The ring requires enabled
keyboard focus. Qt still supplies the indicator, label and click rectangles.

A real `QTabWidget` showed focus on the current tab and moved selection
with mirrored arrow keys. Both labels fit when the bar had room for both
tabs. The existing tab painter and Qt's overflow behavior remain unchanged.

## P2 complete — Toolbar surfaces and states

### Disabled actions and checked fills

Widget polish applied the primary text color to every palette group.
Disabled tool buttons, combos and embedded combo editors now use
`textDisabled` for label text. Tool arrows, split menu chevrons and combo
arrows follow availability. Qt still selects the icon pixmap. A regression
checks the exact disabled artwork color on ordinary and split buttons.

Pressed and checked actions previously shared `surface`. Using
`surfaceRaised` for checked actions separates them from idle, hover and
press in both schemes and leaves the keyboard ring visible. A trial
toolbar filled with `surface` and a bottom rule lost the pressed fill
against the bar. Keep the existing background and separator.

The Qt 6.12.1 offscreen fixture passed in Dark and Light with Inter 10
and 16 pt, both directions and 100%, 125%, 150% and 200% scaling. All
seven Widgets checks passed. At 100% in isolated X11 sessions, the demo
and Okular showed stronger checked fills. Okular's disabled View Mode
label on the welcome screen and Kate's Undo and Redo labels now follow
their icons. View Mode stayed enabled with a PDF open. Dolphin's toolbar
crop matched exactly. Local before/after pairs are in
`build/p2/states-comparison.png` (Inter 10 pt), `build/p2/apps-dark.png`
and `build/p2/apps-light.png` (application defaults). Each original is
above its replacement.

Native and container CTest passed all 116 tests. The container format
check passed. `task check` stopped at clang-tidy on seven findings also
reproduced on the original style source (implicit conversions in menu-bar
handling and the complexity of `drawControl()`).

### Flat toolbar keyboard focus — complete

Qt 6.12.1 sets both `State_HasFocus` and `State_KeyboardFocusChange` on Tab
and Backtab. A click that transfers focus sets only the first of those flags.
Clicking the current keyboard target can retain both. The style now follows
Qt's indication. Enabled flat auto-raise tools get one rounded `borderFocus`
ring over the existing idle, hovered, pressed or checked state. The idle
panel remains transparent. Ordinary and split tools keep their prior outline.

The toolbar fixture passed in HoloNight Dark and Light with Inter 10 and
16 pt, both layout directions and 100%, 125%, 150% and 200% scaling.
It covers Tab, Space, Backtab, pointer focus and disabled tools. Local crops
in `build/p2/comparison.png` show before and after side by side at 10 pt
and 100%, dark above light. Startup toolbar crops matched pixel for pixel
in the Widgets demo, Okular (welcome and PDF), Dolphin and Kate in isolated
dark sessions at 100%.

### Menu-bar and toolbar acceptance

The style now paints menu-bar items and adjoining toolbars in private
helpers. Focused clang-tidy passed for the style and menu-bar fixture,
including the 25-point complexity limit for `drawControl()`. The fixture
checks that a one-pixel gap, a hidden menu bar or a different style
restores Fusion's top rule. A shared edge leaves the rest of the toolbar
unchanged.

On Qt 6.12.1, all 29 focused tests passed at each combination of Dark
and Light with 100%, 125%, 150% and 200% scaling. The menu-bar and
toolbar fixtures exercised Inter 10 and 16 pt in both layout directions.
All 32 before/after crops of the combined controls matched pixel for
pixel (`build/gate/matrix/`). The same held for the top of each window
in isolated X11 sessions at 100% with application fonts in both schemes
(`build/gate/before-*` and `build/gate/after-*`). These covered the
Widgets demo, Okular welcome screen and open PDF, Dolphin and Kate.

All seven Widgets checks passed. The first container run exposed one
more short loop name in the flat toolbar focus test. After renaming it,
`task test` and `task check` both passed all 116 tests. The container
also passed formatting, clang-tidy, QML checks and REUSE lint.

<a id="p3--keep-regression-coverage-representative"></a>

## P3 complete — Keep regression coverage representative

The P1 fixture in `tests/test_style_toolbar.cpp` combines editable zoom,
page navigation, a split button, an ordinary action and a checked tool.
Pair its geometry and interaction assertions with focused crops for visual
review. Retain the P0 caret and focus regression.

`tests/test_style_keyboard.cpp` exercises Tab and Backtab between real
controls, Space, pointer activation, checkbox states and tab selection.
The offscreen matrix passed 96 cases on Qt 6.12.1 across Dark and Light,
Inter 10 and 16 pt, LTR and RTL, and 100%, 125%, 150% and 200% scaling.
Each indicator check samples all four sides of the ring at the size hint.
All seven Widgets checks passed. In isolated dark X11 sessions at 100%,
Tab moved the ring between enabled controls in the Widgets demo, Dolphin
General and KDE Web Search Keywords. The local screenshots are in
`build/keyboard/`. KDE Proxy uses Qt Quick on this system and was excluded
from the Widgets results. Both `task test` and `task check` passed all 116
tests. Container formatting, clang-tidy, QML checks and REUSE also passed.

### Item-view scrolling

The [P4.3 study](performance-roadmap.md#p43--widgets-item-view-scrolling)
found extra work painting repeated file icons in the list. Reusing the last
small SVG reduced full HoloNight list CPU by 20.2% and 18.9% across two
matched Wayland passes. Whole-run p95 rose by up to 0.142 ms in C. No
item layout, selection painting or scrollbar dimension changed.

On Qt 6.12.1, all 96 offscreen cases in `tests/test_style_itemviews.cpp`
passed across Dark and Light, Inter 10 and 16 pt, LTR and RTL, and 100%,
125%, 150% and 200% scaling. The list, tree and table tests move selection
past the viewport, click the check indicator, verify icon and text painting
in mirrored rectangles, operate the scrollbar and restore the selected row.
The icon regression also replaces artwork and changes device ratio while
keeping the physical image size fixed.

Before and after captures in isolated Dark Wayland sessions at 100% matched
pixel for pixel for the Widgets demo Navigation tab and Dolphin Details
after Page Down. Kate's document switcher matched with 75 documents open.
The only screenshot difference was a status-bar highlight outside the list.
Local captures are under `build/p43/`.

### Window resizing

The [P4.4 study](performance-roadmap.md#p44--widgets-window-resizing)
covers the Input and Navigation pages with their toolbar and dock.
All 32 offscreen cases in `tests/test_style_resize.cpp` passed on Qt 6.12.1
with Dark and Light, Inter 10 and 16 pt, LTR and RTL, and 100%, 125%,
150% and 200% scaling. Three shrink and restore cycles check that the
editor keeps focus and selected text, the selected row stays visible,
controls fit and the scrollbar appears, responds and retracts. The
original toolbar, dock, page, editor, list and viewport geometry returns
after each cycle.

At 100% in a private Dark Wayland session, the demo kept its toolbar
and dock visible at 780 × 600 and 900 × 680. The scroll areas exposed
less content at the smaller size. Dolphin reflowed from four columns
to three and back with the same file selected. Kate kept the active
document visible as tabs overflowed. No new overlap or clipping was
apparent. Local captures are under `build/p44/`.

### Item-view interaction

With Frost's default accent, `borderFocus` and `selectionIndicator` both
resolve to `#88C0D0`. Moving the keyboard cursor off a selected item
left the same edge. When the tokens match, focused selection now uses
one two-unit outline drawn inward. Other selected edges keep their
one-unit width. The fill, outer bounds and item layout stay unchanged.
The style enables hover events on the viewport and ignores hover and
focus flags on disabled items.

All 144 offscreen combinations passed for list, tree and table in Dark
and Light with blue and Frost with its default accent, Inter 10 and 16 pt,
LTR and RTL, at 100%, 125%, 150% and 200%. The fixture checks keyboard
movement independent of selection, hover and clearing, Ctrl-press and
release, disabled clicks, multiple selection and window deactivation
and return. The [P4.5 study](performance-roadmap.md#p45--widgets-item-view-interaction)
measures the installed demo separately.

At 100% in isolated Frost Wayland sessions, the demo Navigation page,
Dolphin's selected file and Kate's document switcher showed no duplicate
or clipped outlines. Dolphin uses its own file delegate. Its selection
is a compatibility check. Local captures are under `build/p45/`.

### Popup interaction

On Qt 6.12.1, the selected File action painted up to the menu frame.
Fusion drew a rectangular highlight over the style's rounded fill.
For selected `QMenu` actions, the style now clips Fusion's single paint
pass to the existing inset (two units horizontally and one vertically).
Action geometry, hit areas, shortcut placement and combo delegates stay
unchanged. The pixel regression checks that the outer row edges retain
the idle surface and that the old highlight clears on navigation.

All 144 cases in `tests/test_style_popups.cpp` passed across Dark and
Light with blue and Frost with its default accent, Inter 10 and 16 pt,
LTR and RTL, at 100%, 125%, 150% and 200%. The three tests cover menu
actions, submenus and both editable and non-editable combos. They check
screen bounds, keyboard and pointer navigation, disabled entries,
separators, checkable actions, cancellation, committed choices and focus
restoration. Qt's menu delegate can extend past the combo viewport, so
the tests check visible row height, space for the label and hit testing.

At 100% in private Frost Wayland sessions, the demo File menu, Dolphin
file context menu and Kate File menu moved the highlight and dismissed
without leaving a stale selection on screen. Labels, icons, shortcuts
and submenu arrows remained visible. The demo combo showed all three
options. Local captures are under `build/p46/`. The [P4.6 timings](performance-roadmap.md#p46--widgets-popup-interaction)
use the installed demo in Dark.

### Final acceptance · 2026-12-27

After `task build` on Qt 6.12.1, all seven Widgets checks passed. The
offscreen software matrix passed all 688 focused test executions without
skips. At each scale (100%, 125%, 150% and 200%), we ran 74 tests in Dark
and 74 in Light, both with blue. Frost used its default accent for the
24 item-view and popup tests at each scale.
The fixtures exercised Inter 10 and 16 pt in LTR and RTL,
including caret visibility, focus rings, toolbar and split-button states,
menu navigation, radio buttons, checkboxes, item views, resizing and popups.

The final review used the recorded P0–P3 and P4.3–P4.6 captures and results.
Okular showed “Fit Width” inside one outline on the welcome screen and
with a PDF open. Disabled actions remained distinct, and the split-button
fixture verified independent click targets. Dolphin retained selection
through scrolling and resizing, with usable toolbar and context menus.
Kate kept the active document visible as tabs overflowed and supported
document switching and menu navigation. Dolphin General and KDE Web Search
Keywords showed visible keyboard focus on aligned form controls. The
Widgets demo covered these interactions together, including resize and
popup dismissal.

### Maintenance checklist

| Local check | Acceptance |
| --- | --- |
| Offscreen at 100%, 125%, 150% and 200% | No clipping, overlapping labels or duplicate outlines at normal and enlarged font sizes |
| Okular welcome screen and open PDF | Readable zoom value, distinct enabled and disabled actions, usable dropdown targets |
| Dolphin and Kate | Navigation buttons, menus, tabs and keyboard shortcuts remain usable |
| KDE settings dialogs and Widgets demo | Form controls align, larger text fits, focus stays visible |

Run relevant style tests first, then the local Widgets suite and application
checks for each affected change. Record the Qt version, theme, font, scale
and before/after crops with each visual review.
