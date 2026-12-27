// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C
import Holonight.Core
import Holonight.Controls

Window {
    id: root
    width: 800
    color: HoloniightPalette.background
    height: 600
    property bool recycling: false
    property string workload: "standard"
    property bool asyncIcons: false
    property alias view: list
    property alias rows: records
    property int created: 0
    property int destroyed: 0
    property int pooled: 0
    property int reused: 0
    property int reassigned: 0
    property int peak: 0
    property int target: -1
    readonly property int live: created - destroyed
    property int pitch: workload === "rich" ? 72 : 48

    function step(position: int): void { list.contentY = position }

    ListModel {
        id: records
        Component.onCompleted: {
            for (let i = 0; i < 1000; ++i)
                append({identity: i, chosen: i === 2, available: i % 7 !== 4,
                        caption: "Row " + i, detail: "Detail " + i,
                        info: "ID " + i, folder: i % 2 === 0, actionable: i % 3 !== 0})
        }
    }

    component Lifecycle: QtObject {
        required property int rowIndex
        property int previous: -1
        Component.onCompleted: {
            root.created++
            root.peak = Math.max(root.peak, root.live)
        }
        Component.onDestruction: root.destroyed++
        function pool(): void {
            previous = rowIndex
            root.pooled++
        }
        function reuse(): void {
            if (previous >= 0 && previous !== rowIndex)
                root.reassigned++
            root.reused++
        }
    }

    ListView {
        id: list
        anchors.fill: parent
        model: records
        cacheBuffer: 0
        reuseItems: root.recycling
        delegate: root.workload === "standard" ? standard : shared
    }

    Component {
        id: standard
        C.ItemDelegate {
            id: plain
            required property int index
            required property var model
            width: list.width
            height: root.pitch
            hoverEnabled: true
            text: model.caption
            highlighted: model.chosen
            enabled: model.available
            Lifecycle { id: plainLife; rowIndex: plain.index }
            ListView.onPooled: plainLife.pool()
            ListView.onReused: plainLife.reuse()
        }
    }

    Component {
        id: shared
        HnListDelegate {
            id: row
            required property int index
            required property var model
            width: list.width
            height: root.pitch
            currentItemSelects: false
            topPadding: 0
            bottomPadding: 0
            highlighted: model.chosen
            enabled: model.available
            text: model.caption
            subtitle: model.detail
            metadata: root.workload === "rich" ? model.info : ""
            leadingContent: root.workload === "rich" ? glyph : null
            trailingContent: root.workload === "rich" && model.actionable ? action : null
            Component {
                id: glyph
                HnIcon {
                    asynchronous: root.asyncIcons
                    normalColor: row.contentForeground
                    source: "qrc:/qt/qml/Holonight/Controls/assets/" + (row.model.folder ? "folder.svg" : "edit.svg")
                }
            }
            Component {
                id: action
                C.ToolButton {
                    text: "…"
                    onClicked: root.target = row.model.identity
                }
            }
            Lifecycle { id: sharedLife; rowIndex: row.index }
            ListView.onPooled: sharedLife.pool()
            ListView.onReused: sharedLife.reuse()
        }
    }
}
