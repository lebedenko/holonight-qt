// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Holonight.Core

Rectangle {
    id: ring

    // Leave a gap inside a persistent selection or validation stroke.
    property real outerStroke: 0
    property bool onFill: false
    property color edgeColor: HoloniightPalette.onPrimary
    property bool glowEnabled: false

    objectName: "hnFocusRing"
    anchors.fill: parent
    anchors.margins: outerStroke > 0 ? outerStroke + HnMetrics.borderWidth : 0
    color: "transparent"
    border.color: HoloniightPalette.borderFocus
    border.width: HnMetrics.focusBorderWidth
    Accessible.ignored: true

    Repeater {
        model: ring.glowEnabled && ring.visible ? 3 : 0

        Rectangle {
            required property int index
            readonly property real outset: ring.anchors.margins + 2 * (index + 1)
            anchors.fill: ring
            anchors.margins: -outset
            color: "transparent"
            border.color: HoloniightPalette.focusRing
            border.width: 2
            opacity: (3 - index) / 15
            topLeftRadius: ring.topLeftRadius + outset
            topRightRadius: ring.topRightRadius + outset
            bottomLeftRadius: ring.bottomLeftRadius + outset
            bottomRightRadius: ring.bottomRightRadius + outset
            Accessible.ignored: true
        }
    }

    Rectangle {
        visible: ring.onFill
        anchors.fill: parent
        anchors.margins: HnMetrics.focusBorderWidth
        topLeftRadius: Math.max(0, ring.topLeftRadius - anchors.margins)
        topRightRadius: Math.max(0, ring.topRightRadius - anchors.margins)
        bottomLeftRadius: Math.max(0, ring.bottomLeftRadius - anchors.margins)
        bottomRightRadius: Math.max(0, ring.bottomRightRadius - anchors.margins)
        color: "transparent"
        border.color: ring.edgeColor
        border.width: HnMetrics.borderWidth
        Accessible.ignored: true
    }
}
