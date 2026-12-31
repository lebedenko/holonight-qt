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
    property bool solid: false
    property bool glow: !solid
    property bool elevated: false
    property int surfaceRole: HnSurfaceRole.Control
    property bool accentEdge: false
    property bool outline: false
    property bool focusGlow: false
    property string namePrefix: "hnItemDelegate"
    readonly property bool paintedSelection: enabled && selected
    readonly property real semanticRadius: HnAppearance.roundedRadius(surfaceRole, width, height,
                                                                     HnAppearance.revision)

    objectName: namePrefix + "Base"
    radius: semanticRadius
    color: elevated && (!enabled || paintedSelection || pressed || !hovered) ? colors.surfaceElevated
         : !enabled || paintedSelection ? "transparent"
         : pressed ? colors.surfaceElevated : hovered ? colors.surfaceHover : "transparent"
    border.width: elevated && !paintedSelection ? HnMetrics.borderWidth : 0
    border.color: HoloniightPalette.borderPassive
    Accessible.ignored: true

    Rectangle {
        id: selection
        objectName: row.namePrefix + "SelectedOverlay"
        anchors.fill: parent
        visible: row.paintedSelection
        topLeftRadius: row.topLeftRadius
        topRightRadius: row.topRightRadius
        bottomLeftRadius: row.bottomLeftRadius
        bottomRightRadius: row.bottomRightRadius
        color: row.solid ? (row.pressed ? row.colors.primaryPressed : row.hovered ? row.colors.primaryHover : row.colors.primary)
             : row.glow ? (row.pressed ? row.colors.rowSelectedPressed : row.hovered ? row.colors.rowSelectedHover : row.colors.rowSelected)
             : row.hovered ? row.colors.surfaceSelectedHover : row.colors.surfaceSelected
        border.width: !row.outline ? 0 : row.elevated ? HnMetrics.focusBorderWidth : HnMetrics.borderWidth
        border.color: row.solid ? row.colors.onPrimary : row.colors.primary
        Accessible.ignored: true

        Repeater {
            model: row.paintedSelection && row.glow && row.colors.primary.a > 0 ? 3 : 0

            Rectangle {
                required property int index
                anchors.fill: parent
                anchors.margins: selection.border.width + 2 * index
                color: "transparent"
                border.width: 2
                border.color: row.colors.primary
                opacity: (3 - index) / 15
                topLeftRadius: Math.max(0, row.topLeftRadius - anchors.margins)
                topRightRadius: Math.max(0, row.topRightRadius - anchors.margins)
                bottomLeftRadius: Math.max(0, row.bottomLeftRadius - anchors.margins)
                bottomRightRadius: Math.max(0, row.bottomRightRadius - anchors.margins)
                Accessible.ignored: true
            }
        }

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
        objectName: row.elevated ? "hnFocusRing" : row.namePrefix + "Outline"
        visible: row.enabled && row.cursor
        glowEnabled: row.focusGlow
        outerStroke: row.paintedSelection ? selection.border.width : 0
        topLeftRadius: Math.max(0, row.topLeftRadius - anchors.margins)
        topRightRadius: Math.max(0, row.topRightRadius - anchors.margins)
        bottomLeftRadius: Math.max(0, row.bottomLeftRadius - anchors.margins)
        bottomRightRadius: Math.max(0, row.bottomRightRadius - anchors.margins)
        onFill: row.paintedSelection && row.solid
        edgeColor: row.colors.onPrimary
    }
}
