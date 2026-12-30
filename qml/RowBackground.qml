// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Holonight.Core

Rectangle {
    id: row

    required property var colors
    required property bool selected
    required property bool hovered
    required property bool pressed
    required property bool cursor
    property bool solid: true
    property bool accentEdge: false
    property bool outline: false
    property bool focusGlow: false
    property string namePrefix: "hnItemDelegate"
    readonly property bool paintedSelection: enabled && selected && (solid || !pressed)
    readonly property real semanticRadius: HnAppearance.roundedRadius(HnSurfaceRole.Control, width, height,
                                                                     HnAppearance.revision)

    objectName: namePrefix + "Base"
    radius: semanticRadius
    color: !enabled || paintedSelection ? "transparent"
         : pressed ? colors.surfaceElevated : hovered ? colors.surfaceHover : "transparent"
    Accessible.ignored: true

    Rectangle {
        objectName: row.namePrefix + "SelectedOverlay"
        anchors.fill: parent
        visible: row.paintedSelection
        topLeftRadius: row.topLeftRadius
        topRightRadius: row.topRightRadius
        bottomLeftRadius: row.bottomLeftRadius
        bottomRightRadius: row.bottomRightRadius
        color: !row.solid ? (row.hovered ? row.colors.surfaceSelectedHover : row.colors.surfaceSelected)
             : row.pressed ? row.colors.primaryPressed : row.hovered ? row.colors.primaryHover : row.colors.primary
        border.width: row.outline ? HnMetrics.borderWidth : 0
        border.color: row.solid ? row.colors.onPrimary : HoloniightPalette.selectionIndicator
        Accessible.ignored: true

        Rectangle {
            visible: row.accentEdge
            anchors.left: parent.left
            anchors.leftMargin: row.cursor ? HnMetrics.focusBorderWidth : 0
            anchors.verticalCenter: parent.verticalCenter
            height: Math.max(0, parent.height - 2 * Math.max(row.semanticRadius, HnMetrics.focusBorderWidth))
            width: 2 * HnMetrics.borderWidth
            color: row.colors.onPrimary
            Accessible.ignored: true
        }
    }

    FocusRing {
        objectName: row.namePrefix + "Outline"
        visible: row.enabled && row.cursor
        glowEnabled: row.focusGlow
        outerStroke: row.outline && row.paintedSelection ? HnMetrics.borderWidth : 0
        topLeftRadius: Math.max(0, row.topLeftRadius - anchors.margins)
        topRightRadius: Math.max(0, row.topRightRadius - anchors.margins)
        bottomLeftRadius: Math.max(0, row.bottomLeftRadius - anchors.margins)
        bottomRightRadius: Math.max(0, row.bottomRightRadius - anchors.margins)
        onFill: row.paintedSelection && row.solid
        edgeColor: row.colors.onPrimary
    }
}
