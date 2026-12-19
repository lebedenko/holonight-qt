# Command palette

Each window owns an independent catalog. Applications provide the actions,
localize the titles, and decide which focus scopes can invoke the palette.

```qml
import QtQuick
import QtQuick.Controls as Controls
import Holonight.Core
import Holonight.Controls

Controls.ApplicationWindow {
    id: window
    HnCommandPalette {
        id: palettePopup
        commandModel: HnCommandModel {
            HnCommand {
                commandId: "example.close"
                title: qsTr("Close Window")
                aliases: ["q"]
                onTriggered: window.close()
            }
        }
    }
    Controls.Button {
        text: qsTr("Commands")
        onClicked: palettePopup.open()
    }
}
```

## Core contract

A custom view can import Holonight.Core alone, bind a ListView to HnCommandModel,
write query, bind currentIndex, call moveSelection(delta), and use activateCurrent()
or activate(commandId). Call reset() on entry. The model knows nothing about
invocation prefixes, shortcuts, popup lifetime or application modes.

Commands require an immutable nonempty commandId and a title. Dynamic callers
retain ownership and use registerCommand(command) and unregisterCommand(command).
Duplicate IDs are rejected. Destruction removes the command. Bind visible to
discoverability and enabled to execution eligibility. Results expose commandId,
title, aliases, keywords, category, shortcut, available and matchPositions
(UTF-16 offsets in title). Shortcut text is presentation only.

Empty queries preserve declaration order. Case-insensitive search prefers exact
aliases, exact titles, prefixes, word starts, fuzzy title matches and finally
category or keyword substrings. Ties preserve declaration order. A new query
selects the first enabled result. Changes to the catalog retain the selected
ID when possible. Hidden and disabled actions cannot execute.

## Popup acceptance

The popup owns text editing, selection navigation and dismissal. It closes
before dispatching the chosen ID so a command can open another popup. Escape
and outside clicks cancel. Verify with the Surfaces gallery example, both
runtime styles, a narrow window and a custom Core-only presentation. Keep
application-specific actions, history and argument parsing outside the control.
