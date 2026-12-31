// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as C
import QtQuick.Layouts
import Holonight.Core
import Holonight.impl as Impl

HnSelectableDelegate {
    id: root

    property string title: text
    property string subtitle
    property string statusText
    property Component leadingContent
    property Component trailingContent
    readonly property alias leadingItem: leadingLoader.item
    readonly property alias trailingItem: trailingLoader.item

    background: Impl.RowBackground {
        namePrefix: "hnCardDelegate"
        colors: root.controlColors.colors
        elevated: true
        outline: true
        selected: root.selected
        hovered: root.HnInputInteraction.hoverAllowed && root.hovered
        pressed: root.down
        cursor: root.visualFocus || root.keyboardCursor
        focusGlow: root.focusGlow
        surfaceRole: HnSurfaceRole.Card
        solid: root.solidSelection
        glow: root.selectionGlow
    }
    Accessible.name: root.title
    Accessible.description: root.subtitle

    contentItem: RowLayout {
        spacing: root.semanticSpacing
        Loader {
            id: leadingLoader
            active: root.leadingContent !== null
            visible: active
            sourceComponent: root.leadingContent
        }
        ColumnLayout {
            spacing: Math.max(2, root.semanticSpacing / 2)
            Layout.fillWidth: true
            HnLabel {
                role: HnTypographyRole.Body
                font.bold: true
                rawText: root.title
                color: root.contentForeground
                Layout.fillWidth: true
            }
            HnLabel {
                role: HnTypographyRole.Caption
                rawText: root.subtitle
                color: root.mutedForeground
                wrapMode: Text.WordWrap
                visible: text.length > 0
                Layout.fillWidth: true
            }
            HnLabel {
                role: HnTypographyRole.Caption
                rawText: root.statusText
                color: root.secondaryForeground
                visible: text.length > 0
                Layout.fillWidth: true
            }
        }
        Loader {
            id: trailingLoader
            active: root.trailingContent !== null
            visible: active
            sourceComponent: root.trailingContent
        }
    }
}
