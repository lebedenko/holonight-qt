// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Holonight.Core
import Holonight.impl as Impl

T.ItemDelegate {
    id: root

    enum SelectionStyle {
        Fill,
        AccentEdge,
        Outline
    }

    property int sizeRole: HnControlSize.Normal
    property int selectionStyle: HnSelectableDelegate.Fill
    readonly property int resolvedSizeRole: HnMetrics.normalizedSizeRole(root.sizeRole)
    property bool keyboardCursor: false
    property bool focusGlow: false
    property bool currentItemSelects: true
    readonly property bool selected: root.highlighted || root.checked || (root.currentItemSelects && root.ListView ? root.ListView.isCurrentItem : false)
    readonly property real semanticSpacing: HnMetrics.internalSpacing(root.resolvedSizeRole)
    readonly property color outlineColor: solidSelection && selected ? contentForeground
                                        : visualFocus || keyboardCursor ? HoloniightPalette.borderFocus
                                        : HoloniightPalette.selectionIndicator

    implicitWidth: Math.max(160, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(HnMetrics.controlHeight(root.resolvedSizeRole), implicitContentHeight + topPadding + bottomPadding)
    padding: HnMetrics.horizontalPadding(root.resolvedSizeRole)
    spacing: root.semanticSpacing
    hoverEnabled: true

    readonly property Impl.ControlPalette controlColors: Impl.ControlPalette {
        palette: root.palette
        appearanceDefaults: true
        colorGroup: !root.enabled ? Impl.ControlPalette.Disabled
                                 : (root.Window.window && !root.Window.window.active
                                    ? Impl.ControlPalette.Inactive : Impl.ControlPalette.Active)
        textRole: Impl.ControlPalette.WindowText
        fillRole: Impl.ControlPalette.Base
    }

    property bool solidSelection: true
    readonly property color contentForeground: !enabled ? controlColors.colors.textDisabled
                                            : solidSelection && selected ? controlColors.colors.onPrimary
                                            : controlColors.colors.textPrimary
    readonly property color secondaryForeground: !enabled || (solidSelection && selected)
                                              ? contentForeground : HoloniightPalette.textSecondary
    readonly property color mutedForeground: !enabled || (solidSelection && selected)
                                          ? contentForeground : controlColors.colors.textMuted

    background: Impl.RowBackground {
        namePrefix: "hnSelectableDelegate"
        colors: root.controlColors.colors
        selected: root.selected
        hovered: root.HnInputInteraction.hoverAllowed && root.hovered
        pressed: root.down
        cursor: root.visualFocus || root.keyboardCursor
        focusGlow: root.focusGlow
        solid: root.solidSelection
        accentEdge: root.selectionStyle === HnSelectableDelegate.AccentEdge
        outline: root.selectionStyle === HnSelectableDelegate.Outline
    }
}
