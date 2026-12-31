// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Holonight.Core
import Holonight.impl as Impl

T.ItemDelegate {
    id: root

    readonly property Impl.ControlPalette controlColors: Impl.ControlPalette {
        palette: root.palette
        colorGroup: !root.enabled ? Impl.ControlPalette.Disabled
                                 : (root.Window.window && !root.Window.window.active
                                    ? Impl.ControlPalette.Inactive : Impl.ControlPalette.Active)
        textRole: Impl.ControlPalette.WindowText
        fillRole: Impl.ControlPalette.Base
    }

    property bool keyboardCursor: visualFocus
    readonly property color contentForeground: !enabled ? controlColors.colors.textDisabled
                                            : highlighted || checked ? controlColors.colors.rowForeground
                                            : controlColors.colors.textPrimary

    property real topLeftRadius: -1
    property real topRightRadius: -1
    property real bottomLeftRadius: -1
    property real bottomRightRadius: -1

    font.family: HolonightTheme.uiFont
    font.pointSize: HolonightTheme.bodySize

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: 8
    spacing: 8
    hoverEnabled: true

    contentItem: RowLayout {
        spacing: root.spacing
        LayoutMirroring.enabled: root.mirrored

        HnIcon {
            source: root.icon.source
            name: root.icon.source.toString().length > 0 ? "" : root.icon.name
            visible: root.icon.name.length > 0 || root.icon.source.toString().length > 0
            size: HnMetrics.iconSize(HnControlSize.Compact)
            iconState: root.enabled ? HnIcon.Normal : HnIcon.Disabled
            normalColor: root.contentForeground
            disabledColor: root.controlColors.colors.textDisabled
            Layout.alignment: Qt.AlignVCenter
        }

        Text {
            objectName: "hnItemDelegateLabel"
            text: root.text
            font: root.font
            color: root.contentForeground
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            textFormat: Text.PlainText
            Layout.fillWidth: true
        }
    }

    background: Impl.RowBackground {
        implicitWidth: 100
        implicitHeight: 32
        colors: root.controlColors.colors
        selected: root.highlighted || root.checked
        hovered: root.HnInputInteraction.hoverAllowed && root.hovered
        pressed: root.down
        cursor: root.keyboardCursor
        topLeftRadius: root.topLeftRadius >= 0 ? root.topLeftRadius : semanticRadius
        topRightRadius: root.topRightRadius >= 0 ? root.topRightRadius : semanticRadius
        bottomLeftRadius: root.bottomLeftRadius >= 0 ? root.bottomLeftRadius : semanticRadius
        bottomRightRadius: root.bottomRightRadius >= 0 ? root.bottomRightRadius : semanticRadius
    }
}
