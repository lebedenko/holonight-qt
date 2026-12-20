# Quick selection and keyboard interaction

V2 builds on [palette foundations](../theme-usage-foundations/DESIGN.md).
The [umbrella contract](../../../../docs/design/theme-usage.md) defines the state
matrix. The provider owns painting and leaves commitment to the model or Qt.

## V2.1 — List selection

`Holonight.impl.RowBackground` accepts independent selection, hover, press and
cursor inputs. Disabled rows keep their model state and suppress feedback.
A transparent base underneath selection preserves exact highlight alpha.
Press takes precedence over hover. The selected pair uses the resolved primary
fill and on-primary foreground across text, metadata and semantic glyphs.
AccentEdge and Outline add foreground decoration. Cards and thumbnails keep
their quiet selection. The renderer follows the existing control radius and
the four independent dropdown corner overrides.

Shared rows retain the current-item selection default. Consumers using an
independent candidate must opt out and supply `keyboardCursor`. Custom slots
can bind `contentForeground` and `secondaryForeground` without affecting
artwork or nested controls. The command palette opts out and keeps its
query editor and matching logic. Shared row palette resolution applies
explicit control and application brushes over live appearance defaults,
including under Fusion. Assigning a complete palette to a row would overwrite
individual caller bindings.

## V2.2 — Dropdowns

Both styles of dropdown use `currentIndex` for committed content and
`highlightedIndex` for navigation and scrolling. Native Qt owns opening,
activation, escape and outside dismissal. The icon variant keeps the
runtime style's ItemDelegate and supplies its own label and background.
The popup's opening suppression also runs for pointer activation, so
`hoverAllowed` cannot establish keyboard intent. A separate window-local
`keyboardInput` flag follows non-modifier keys, real mouse movement,
mouse activation and touch begin. It never accepts events.

## V2.3 — Focus

The private FocusRing paints inside the owning rectangle and uses scheme
focus independently of Highlight. A filled target gets an inner edge.
Selected cards and invalid fields retain their semantic stroke with a gap
before the ring. Controls use visual focus, text editors use active focus
with Tab, Backtab or shortcut reasons, and the text area forwards focus
through its scopes. Wrappers delegate painting to the child. Circular
indicators retain their geometry and tabs leave the selected bar exposed.
No new runtime style dependency enters Core. No Widget policy changes.

## Local acceptance

The resolver covers 16 schemes and five accents, with 240 contrast checks.
Quick palette and smoke tests cover selected foregrounds, transparency,
held selection, focus edges and persistent errors. Dropdown, input and
window tests exercise stationary pointers, reopening, model changes and
live transitions with the candidate, editor and scroll position intact.
The Controls Gallery's Lists & Selection page provides interactive examples.

Ignored `build/v2/before` and `build/v2/after` contain offscreen comparisons
from separate native installations. The render matrix covers all schemes
and 64 combinations of Dark, Light, Mocha and Latte, scales 1, 1.25, 1.5 and
2, and rounded, chamfered, hybrid and zero-radius settings. Checks sample
fill, glyphs, text and cursor pixels. Existing rectangular controls use
their owning rounded geometry even in profiles that chamfer other surfaces.

The [rollout ledger](../../../../docs/initiatives/theme-usage/TASKS.md)
records the five consumer fixtures. They load source components with sample
models and assets against the isolated installation. Full application
acceptance remains with the consumer milestones.

All 116 native CTest entries passed across the main run and private D-Bus
reruns, including installed-package acceptance, demo and gallery startup,
import policy and Widget regressions. The QML lint target completed with
existing warnings for breadcrumb natural width and a key sequence expression.
