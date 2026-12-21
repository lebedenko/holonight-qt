// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

pragma ComponentBehavior: Bound
import QtQuick
import Holonight.Core
import Holonight.Controls

Window {
    id: root
    width: 800
    height: 600
    property int changes: 0
    function reload(): void { HnAppearance.reload() }

    Grid {
        columns: 10
        Repeater {
            model: 100
            HnSurfaceFrame {
                width: 80
                height: 60
                HnIconButton {
                    anchors.centerIn: parent
                    icon.source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"
                    readonly property color sample: HoloniightPalette.primary
                    onSampleChanged: root.changes++
                }
            }
        }
    }
}
