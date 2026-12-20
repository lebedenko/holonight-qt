// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Holonight.Core

Rectangle {
    id: ring

    // Leave a gap inside a persistent selection or validation stroke.
    property real outerStroke: 0
    property bool onFill: false
    property color edgeColor: HoloniightPalette.onPrimary

    objectName: "hnFocusRing"
    anchors.fill: parent
    anchors.margins: outerStroke > 0 ? outerStroke + HnMetrics.borderWidth : 0
    color: "transparent"
    border.color: HoloniightPalette.borderFocus
    border.width: HnMetrics.focusBorderWidth
    Accessible.ignored: true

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
