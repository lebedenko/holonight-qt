// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls as C
import Holonight.Core
import Holonight.impl as Impl

C.TextField {
    id: root
    palette: compositePalette.appearancePalette
    property bool hasError: false

    readonly property Impl.ControlPalette compositePalette: Impl.ControlPalette {}

    readonly property Impl.ControlPalette frameColors: Impl.ControlPalette {
        palette: root.palette
        colorGroup: !root.enabled ? Impl.ControlPalette.Disabled
                                 : (root.Window.window && !root.Window.window.active
                                    ? Impl.ControlPalette.Inactive : Impl.ControlPalette.Active)
        textRole: Impl.ControlPalette.Text
        fillRole: Impl.ControlPalette.Base
    }

    font.family: HolonightTheme.uiFont
    font.pointSize: HolonightTheme.bodySize

    property int sizeRole: HnControlSize.Normal
    property Component leadingContent
    property Component trailingContent
    property string shortcutHint

    readonly property int resolvedSizeRole: HnMetrics.normalizedSizeRole(root.sizeRole)
    readonly property bool clearButtonVisible: clearButton.visible

    implicitHeight: HnMetrics.controlHeight(root.resolvedSizeRole)
    leftPadding: HnMetrics.horizontalPadding(root.resolvedSizeRole)
                 + leadingArea.width + HnMetrics.internalSpacing(root.resolvedSizeRole)
    rightPadding: HnMetrics.horizontalPadding(root.resolvedSizeRole)
                  + trailingArea.width
                  + (trailingArea.width > 0 ? HnMetrics.internalSpacing(root.resolvedSizeRole) : 0)

    background: Rectangle {
        readonly property real semanticRadius: HnAppearance.roundedRadius(HnSurfaceRole.Control,
                                                                          width, height,
                                                                          HnAppearance.revision)

        implicitWidth: 200
        implicitHeight: 32

        color: root.frameColors.colors.surface
        radius: semanticRadius

        border.width: root.hasError ? HnMetrics.focusBorderWidth : HnMetrics.borderWidth
        border.color: root.hasError ? root.frameColors.colors.borderUrgent : root.frameColors.colors.borderPassive

        Impl.FocusRing {
            visible: root.enabled && root.activeFocus
                     && (root.focusReason === Qt.TabFocusReason || root.focusReason === Qt.BacktabFocusReason
                         || root.focusReason === Qt.ShortcutFocusReason)
            outerStroke: root.hasError ? HnMetrics.focusBorderWidth : 0
            radius: Math.max(0, parent.radius - anchors.margins)
        }

        opacity: root.enabled ? 1.0 : 0.5

        Behavior on border.color { ColorAnimation { duration: 80 } }
    }

    Keys.priority: Keys.BeforeItem
    Keys.onEscapePressed: event => {
        if (root.length > 0) {
            root.clear()
            event.accepted = true
        } else {
            event.accepted = false
        }
    }

    Item {
        id: leadingArea

        objectName: "hnSearchLeadingArea"
        anchors.left: parent.left
        anchors.leftMargin: HnMetrics.horizontalPadding(root.resolvedSizeRole)
        anchors.verticalCenter: parent.verticalCenter
        width: customLeadingLoader.active
               ? Math.max(customLeadingLoader.implicitWidth, customLeadingLoader.width)
               : HnMetrics.iconSize(root.resolvedSizeRole)
        height: Math.max(HnMetrics.iconSize(root.resolvedSizeRole),
                         customLeadingLoader.implicitHeight)

        HnIcon {
            paletteContext: root.palette
            objectName: "hnSearchDefaultIcon"
            anchors.centerIn: parent
            source: Qt.resolvedUrl("assets/search.svg")
            size: HnMetrics.iconSize(root.resolvedSizeRole)
            mutedColor: root.frameColors.colors.textMuted
            activeColor: accentColor
            iconState: !root.enabled ? HnIcon.Disabled
                       : root.activeFocus || root.length > 0 ? HnIcon.Active : HnIcon.Muted
            visible: !customLeadingLoader.active
        }

        Loader {
            id: customLeadingLoader

            objectName: "hnSearchCustomLeading"
            anchors.centerIn: parent
            active: root.leadingContent !== null
            sourceComponent: root.leadingContent
        }
    }

    Row {
        id: trailingArea

        objectName: "hnSearchTrailingArea"
        anchors.right: parent.right
        anchors.rightMargin: HnMetrics.horizontalPadding(root.resolvedSizeRole)
        anchors.verticalCenter: parent.verticalCenter
        spacing: HnMetrics.internalSpacing(root.resolvedSizeRole)

        Loader {
            id: customTrailingLoader

            objectName: "hnSearchCustomTrailing"
            anchors.verticalCenter: parent.verticalCenter
            active: root.trailingContent !== null
            sourceComponent: root.trailingContent
        }

        HnLabel {
            objectName: "hnSearchShortcutHint"
            anchors.verticalCenter: parent.verticalCenter
            visible: root.enabled && !root.readOnly && !root.clearButtonVisible
                     && !customTrailingLoader.active && root.shortcutHint.length > 0
            role: HnTypographyRole.Caption
            rawText: root.shortcutHint
            color: HoloniightPalette.textSecondary
            Accessible.ignored: true
        }

        T.AbstractButton {
            id: clearButton

            objectName: "hnSearchClearButton"
            property string accessibleName: qsTr("Clear search")

            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: HnMetrics.iconSize(root.resolvedSizeRole)
            implicitHeight: HnMetrics.iconSize(root.resolvedSizeRole)
            visible: root.enabled && !root.readOnly && root.length > 0
            activeFocusOnTab: false
            Accessible.role: Accessible.Button
            Accessible.name: clearButton.accessibleName

            onClicked: {
                root.clear()
                root.forceActiveFocus()
            }

            contentItem: HnIcon {
                paletteContext: root.palette
                source: Qt.resolvedUrl("assets/clear.svg")
                size: HnMetrics.iconSize(root.resolvedSizeRole)
                iconState: !clearButton.enabled ? HnIcon.Disabled : (clearButton.down ? HnIcon.Active : HnIcon.Muted)
            }

            background: Item {}
        }
    }
}
