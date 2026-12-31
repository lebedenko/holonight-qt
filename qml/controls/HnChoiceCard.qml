// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls as C
import QtQuick.Layouts
import Holonight.Core
import Holonight.impl as Impl

T.CheckDelegate {
    id: root

    property string title: text
    property string description
    property Component thumbnailContent
    readonly property alias thumbnailItem: thumbnailLoader.item

    implicitWidth: Math.max(180, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    padding: 10
    spacing: 8
    hoverEnabled: true
    Accessible.name: root.title
    Accessible.description: root.description

    contentItem: ColumnLayout {
        spacing: root.spacing
        Loader {
            id: thumbnailLoader
            active: root.thumbnailContent !== null
            visible: active
            sourceComponent: root.thumbnailContent
            Layout.fillWidth: true
        }
        HnLabel {
            role: HnTypographyRole.Body
            font.bold: true
            rawText: root.title
            color: root.contentForeground
            Layout.fillWidth: true
        }
        HnLabel {
            role: HnTypographyRole.Caption
            rawText: root.description
            color: root.checked || !root.enabled ? root.contentForeground : HoloniightPalette.textMuted
            wrapMode: Text.WordWrap
            visible: text.length > 0
            Layout.fillWidth: true
        }
    }
    readonly property Impl.ControlPalette controlColors: Impl.ControlPalette {
        palette: root.palette
        appearanceDefaults: true
        colorGroup: !root.enabled ? Impl.ControlPalette.Disabled
                                 : (root.Window.window && !root.Window.window.active
                                    ? Impl.ControlPalette.Inactive : Impl.ControlPalette.Active)
    }
    readonly property color contentForeground: !enabled ? controlColors.colors.textDisabled
                                            : checked ? controlColors.colors.rowForeground
                                            : controlColors.colors.textPrimary

    background: Impl.RowBackground {
        namePrefix: "hnChoiceCard"
        colors: root.controlColors.colors
        elevated: true
        outline: true
        selected: root.checked
        hovered: root.HnInputInteraction.hoverAllowed && root.hovered
        pressed: root.down
        cursor: root.visualFocus
    }

}
