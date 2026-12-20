// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

import QtQuick
import QtQuick.Templates as T
import Holonight.Core
import Holonight.impl as Impl

T.Switch {
    id: root

    readonly property Impl.ControlPalette controlColors: Impl.ControlPalette {
        palette: root.palette
        colorGroup: !root.enabled ? Impl.ControlPalette.Disabled
                                 : (root.Window.window && !root.Window.window.active
                                    ? Impl.ControlPalette.Inactive : Impl.ControlPalette.Active)
        textRole: Impl.ControlPalette.WindowText
        fillRole: Impl.ControlPalette.Base
    }

    font.family: HolonightTheme.uiFont
    font.pointSize: HolonightTheme.bodySize

    property int sizeRole: HnControlSize.Normal
    readonly property int resolvedSizeRole: HnMetrics.normalizedSizeRole(root.sizeRole)

    readonly property real indicatorTrackWidth: {
        switch (root.resolvedSizeRole) {
        case HnControlSize.Xs: return 24
        case HnControlSize.Compact: return 28
        case HnControlSize.Large: return 44
        case HnControlSize.Hero: return 56
        default: return 34
        }
    }
    readonly property real indicatorTrackHeight: {
        switch (root.resolvedSizeRole) {
        case HnControlSize.Xs: return 12
        case HnControlSize.Compact: return 14
        case HnControlSize.Large: return 22
        case HnControlSize.Hero: return 28
        default: return 16
        }
    }
    readonly property real indicatorThumbSize: {
        switch (root.resolvedSizeRole) {
        case HnControlSize.Xs: return 8
        case HnControlSize.Compact: return 10
        case HnControlSize.Large: return 16
        case HnControlSize.Hero: return 22
        default: return 12
        }
    }
    readonly property real indicatorThumbMargin: {
        switch (root.resolvedSizeRole) {
        case HnControlSize.Large:
        case HnControlSize.Hero:
            return 3
        default:
            return 2
        }
    }

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitIndicatorWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    padding: {
        switch (root.resolvedSizeRole) {
        case HnControlSize.Xs: return 2
        case HnControlSize.Compact: return 3
        case HnControlSize.Large: return 6
        case HnControlSize.Hero: return 8
        default: return 4
        }
    }
    spacing: HnMetrics.internalSpacing(root.resolvedSizeRole)

    indicator: Item {
        implicitWidth: root.indicatorTrackWidth
        implicitHeight: root.indicatorTrackHeight
        x: root.mirrored ? root.width - width - root.rightPadding : root.leftPadding
        anchors.verticalCenter: parent.verticalCenter

        // Track
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: {
                if (!root.enabled)  return root.controlColors.colors.surface
                if (root.checked)   return (root.HnInputInteraction.hoverAllowed && root.hovered) ? root.controlColors.colors.primaryHover : root.controlColors.colors.primary
                return (root.HnInputInteraction.hoverAllowed && root.hovered) ? root.controlColors.colors.textMuted : root.controlColors.colors.borderPassive
            }

            Behavior on color { ColorAnimation { duration: 150 } }
        }

        // Keep the focus border outside the track fill, with a two-pixel gap.
        Rectangle {
            anchors.fill: parent
            anchors.margins: -Math.min(root.padding, 2 + HnMetrics.focusBorderWidth)
            radius: height / 2
            color: "transparent"
            border.color: root.controlColors.colors.borderFocus
            border.width: HnMetrics.focusBorderWidth
            visible: root.visualFocus
        }

        // Thumb
        Rectangle {
            width: root.indicatorThumbSize
            height: root.indicatorThumbSize
            radius: height / 2
            anchors.verticalCenter: parent.verticalCenter
            x: root.visualPosition * (parent.width - width - 2 * root.indicatorThumbMargin)
               + root.indicatorThumbMargin

            color: {
                if (!root.enabled) return root.controlColors.colors.disabledThumb
                return root.checked ? root.controlColors.colors.onPrimary : root.controlColors.colors.textPrimary
            }

            Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.InOutQuad } }
            Behavior on color { ColorAnimation { duration: 150 } }
        }
    }

    contentItem: Text {
        leftPadding: !root.mirrored && root.indicator ? root.indicator.width + root.spacing : 0
        rightPadding: root.mirrored && root.indicator ? root.indicator.width + root.spacing : 0
        text: root.text
        font: root.font
        color: root.enabled ? root.controlColors.colors.textPrimary : root.controlColors.colors.textDisabled
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
    }
}
