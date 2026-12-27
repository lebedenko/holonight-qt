// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C
import QtQuick.Layouts
import Holonight.Core
import Holonight.Controls

Window {
    id: root
    width: 800
    height: 600
    color: HoloniightPalette.surface
    property string workload: "settings"
    property int initialWidth: 760
    readonly property string heading: "Override the default appearance for every application in this workspace"
    readonly property string details: "Choose how applications display controls and supporting text on smaller screens.\nChanges apply immediately."

    Flickable {
        id: viewport
        objectName: "panel"
        width: root.initialWidth
        height: parent.height
        contentWidth: width
        contentHeight: content.implicitHeight
        clip: true
        Loader {
            id: content
            width: viewport.width
            sourceComponent: root.workload === "anchors" ? reference
                           : root.workload === "standard" ? standard
                           : root.workload === "forms" ? forms : settings
        }
    }
    component Editor: C.TextField {
        objectName: "editor"
        text: "Workspace"
        cursorVisible: false
    }
    component Toggle: C.Switch {
        objectName: "toggle"
        checked: true
    }
    component Range: C.Slider { value: 0.6 }
    Component {
        id: reference
        Item {
            implicitHeight: 240
            Text { anchors.fill: parent; color: HoloniightPalette.textPrimary; text: root.heading; wrapMode: Text.WordWrap }
            Rectangle { anchors.centerIn: parent; width: parent.width; height: 30; color: root.palette.mid }
        }
    }
    Component {
        id: standard
        ColumnLayout {
            C.Label { text: root.heading; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            Toggle {}
            C.Label { text: root.details; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            Range { Layout.fillWidth: true }
            Editor { Layout.fillWidth: true }
        }
    }
    Component {
        id: forms
        ColumnLayout {
            HnFormField {
                Layout.fillWidth: true
                labelText: "Enabled"
                helperText: root.details
                Toggle {}
            }
            HnFormField {
                Layout.fillWidth: true
                labelText: "Scale"
                helperText: root.heading
                Range {}
            }
            HnFormField {
                Layout.fillWidth: true
                labelText: "Name"
                hasError: true
                errorText: root.details
                Editor {}
            }
        }
    }
    Component {
        id: settings
        ColumnLayout {
            HnSettingsRow {
                Layout.fillWidth: true
                titleText: root.heading
                descriptionText: root.details
                dividerVisible: true
                leadingContent: Component {
                    HnIconButton { icon.source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg" }
                }
                Toggle {}
            }
            HnSettingsRow {
                Layout.fillWidth: true
                titleText: root.heading
                descriptionText: root.details
                stacked: true
                dividerVisible: true
                Range {}
            }
            HnSettingsRow {
                Layout.fillWidth: true
                titleText: "Workspace"
                descriptionText: root.details
                stacked: true
                Editor {}
            }
        }
    }
}
