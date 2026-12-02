// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

import QtQuick
import QtQuick.Templates as T
import Holonight.Core
import Holonight.impl as Impl

T.ProgressBar {
    id: root

    readonly property Impl.ControlPalette controlColors: Impl.ControlPalette {
        palette: root.palette
        colorGroup: !root.enabled ? Impl.ControlPalette.Disabled
                                 : (root.Window.window && !root.Window.window.active
                                    ? Impl.ControlPalette.Inactive : Impl.ControlPalette.Active)
        textRole: Impl.ControlPalette.WindowText
        fillRole: Impl.ControlPalette.Base
    }

    property real barHeight: 8

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    contentItem: Item {
        id: track

        readonly property real segmentFraction: 0.3
        property real leadingPosition: 0
        readonly property real trailingEdge: Math.max(0, leadingPosition - segmentFraction) * width
        readonly property real leadingEdge: Math.min(1, leadingPosition) * width

        implicitWidth: 200
        implicitHeight: root.barHeight

        Rectangle {
            id: indicator

            objectName: "hnProgressBarIndicator"
            x: root.indeterminate ? track.trailingEdge : 0
            width: root.indeterminate ? track.leadingEdge - track.trailingEdge : track.width * root.visualPosition
            height: root.contentItem.height
            radius: height / 2
            color: root.controlColors.colors.primary

            SequentialAnimation {
                objectName: "hnProgressBarIndeterminateAnimation"
                running: root.indeterminate && root.visible
                loops: Animation.Infinite

                NumberAnimation {
                    target: track
                    property: "leadingPosition"
                    from: 0
                    to: track.segmentFraction
                    duration: 250
                    easing.type: Easing.OutSine
                }

                NumberAnimation {
                    target: track
                    property: "leadingPosition"
                    from: track.segmentFraction
                    to: 1
                    duration: 700
                    easing.type: Easing.InOutSine
                }

                NumberAnimation {
                    target: track
                    property: "leadingPosition"
                    from: 1
                    to: 1 + track.segmentFraction
                    duration: 250
                    easing.type: Easing.InSine
                }
            }
        }
    }

    background: Rectangle {
        implicitWidth: 200
        implicitHeight: root.barHeight
        radius: height / 2
        color: root.controlColors.colors.surface
    }
}
