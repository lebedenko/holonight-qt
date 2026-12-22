# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Generate paired QML workloads from the same geometry and interaction code."""

HEADER = """pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C
"""
SHARED = "import Holonight.Core\nimport Holonight.Controls\n"
ICON = 'icon.source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"'
GRID = {
    "buttons100": 'C.Button { text: "Run";',
    "buttons1000": 'C.Button { text: "Run";',
    "resize": 'C.Button { text: "Run";',
    "surface": "HnSurfaceFrame { onResolvedShapeChanged: root.changes++;",
    "rectangle": "Rectangle { radius: 6; border.width: 1;",
    "icon": "HnIconButton { " + ICON + ";",
    "async": "HnIconButton { asynchronousIcon: true; " + ICON + ";",
    "tool": "C.ToolButton { " + ICON + ";",
}
WINDOW = """Window {
    id: root
    width: 800
    height: 600
    property int changes: 0
    property int created: 0
    property int destroyed: 0
"""
FOCUS = """
    function step(i: int): void {
        const forward = i < buttons.count
        const button = buttons.itemAt(forward ? i : 2 * buttons.count - 2 - i)
        button.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason)
        if (button.activeFocus && button.visualFocus) root.changes++
    }
    Grid {
        columns: 10
        Repeater {
            id: buttons
            model: 100
            C.Button {
                text: "Run"
                width: 80
                height: 60
            }
        }
    }
"""
LIST = """
    function step(i: int): void { view.contentY = i * 24 }
    ListView {
        id: view
        anchors.fill: parent
        model: 1000
        delegate: TYPE {
            required property int index
            width: 800
            height: 48
            text: "Row " + index
            Component.onCompleted: root.created++
            Component.onDestruction: root.destroyed++
        }
    }
"""
POPUP = """
    function step(i: int): void {
        if (i % 2 === 0) popup.open()
        else popup.close()
    }
    C.Popup {
        id: popup
        width: 240
        height: 140
        enter: Transition {}
        exit: Transition {}
        C.Button { text: "Run" }
    }
"""


def fixtures(directory):
    (directory / "button.qml").write_text(
        HEADER + WINDOW + '    C.Button { text: "Run" }\n}\n'
    )
    (directory / "buttonsFocus.qml").write_text(HEADER + WINDOW + FOCUS + "}\n")
    (directory / "popup.qml").write_text(HEADER + WINDOW + POPUP + "}\n")
    for name, delegate in (("list", "HnListDelegate"), ("delegate", "C.ItemDelegate")):
        (directory / (name + ".qml")).write_text(
            HEADER + SHARED + WINDOW + LIST.replace("TYPE", delegate) + "}\n"
        )
    for name, delegate in GRID.items():
        imports = (
            HEADER
            if name.startswith("buttons") or name == "resize"
            else HEADER + SHARED
        )
        count = 1000 if name == "buttons1000" else 100
        (directory / (name + ".qml")).write_text(
            imports
            + WINDOW
            + f"""
    function step(i: int): void {{ root.width = 800 + (i % 60) * 2 }}
    Grid {{
        columns: 10
        Repeater {{
            model: {count}
            {delegate}
                width: root.width / 10
                height: 60
                onWidthChanged: root.changes++
            }}
        }}
    }}
}}
"""
        )
