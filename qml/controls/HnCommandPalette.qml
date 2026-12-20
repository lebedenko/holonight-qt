// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as C
import Holonight.Core

C.Popup {
    id: root

    property HnCommandModel commandModel: HnCommandModel {}
    readonly property int gap: HnMetrics.internalSpacing(HnControlSize.Normal)
    readonly property int rowHeight: HnMetrics.controlHeight(HnControlSize.Normal)

    parent: C.Overlay.overlay
    modal: true
    focus: true
    dim: false
    padding: gap
    width: parent ? Math.max(0, Math.min(640, parent.width - 32)) : 0
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.min(48, Math.round(parent.height / 12)) : 0
    height: parent ? Math.max(0, Math.min(parent.height - 2 * y,
        3 * gap + input.implicitHeight + rowHeight * Math.max(1, Math.min(10, commandModel.count)))) : 0
    closePolicy: C.Popup.CloseOnPressOutside | C.Popup.CloseOnEscape

    QtObject {
        id: state
        property Item previous
        property string pending: ""
        property HnCommandModel source
    }

    function accept(id: string): void {
        if (!root.opened || !id || state.pending)
            return
        state.source = root.commandModel
        state.pending = id
        root.close()
    }

    onAboutToShow: {
        state.previous = parent.Window.window.activeFocusItem
        input.clear()
        commandModel.reset()
    }
    onOpened: input.forceActiveFocus()
    onClosed: {
        const previous = state.previous
        const id = state.pending
        const source = state.source
        state.previous = null
        state.pending = ""
        state.source = null
        if (previous && previous.visible && previous.enabled)
            previous.forceActiveFocus()
        if (source && source === commandModel && id)
            source.activate(id)
    }

    background: Rectangle {
        color: HoloniightPalette.surfaceRaised
        radius: HnAppearance.roundedRadius(HnSurfaceRole.Control, width, height, HnAppearance.revision)
        border.width: HnMetrics.borderWidth
        border.color: HoloniightPalette.borderPassive
    }

    contentItem: ColumnLayout {
        spacing: root.gap

        HnSearchField {
            id: input
            objectName: "commandQuery"
            Layout.fillWidth: true
            placeholderText: qsTr("Search commands")
            Accessible.name: placeholderText
            Accessible.description: results.currentItem ? results.currentItem.Accessible.name : empty.rawText
            leadingContent: HnLabel { rawText: ":" }
            onTextChanged: root.commandModel.query = text
            // Intercept Escape before the search field's clear-on-Escape handler.
            Keys.forwardTo: [navigation]
            Item {
                id: navigation
                Keys.onPressed: event => {
                    if (input.inputMethodComposing)
                        return
                    const page = Math.max(1, Math.floor(results.height / root.rowHeight))
                    switch (event.key) {
                    case Qt.Key_Escape: root.close(); break
                    case Qt.Key_Return:
                    case Qt.Key_Enter:
                        if (!event.isAutoRepeat)
                            root.accept(root.commandModel.currentCommandId)
                        break
                    case Qt.Key_Up:
                    case Qt.Key_Backtab: root.commandModel.moveSelection(-1); break
                    case Qt.Key_Down:
                    case Qt.Key_Tab: root.commandModel.moveSelection(1); break
                    case Qt.Key_PageUp: root.commandModel.moveSelection(-page); break
                    case Qt.Key_PageDown: root.commandModel.moveSelection(page); break
                    default: return
                    }
                    event.accepted = true
                }
            }
        }

        ListView {
            id: results
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.commandModel
            currentIndex: root.commandModel.currentIndex
            highlightMoveDuration: 0
            C.ScrollBar.vertical: C.ScrollBar {}
            HnLabel {
                id: empty
                anchors.centerIn: parent
                visible: !results.count
                rawText: qsTr("No matching commands")
            }
            delegate: HnListDelegate {
                id: row
                required property var model
                required property int index
                width: results.width
                height: root.rowHeight
                enabled: model.available
                currentItemSelects: false
                keyboardCursor: index === root.commandModel.currentIndex && row.HnInputInteraction.keyboardInput
                focusPolicy: Qt.NoFocus
                title: model.title
                Accessible.description: hints
                readonly property string hints: model.aliases.concat([model.shortcut]).filter(
                    (s, i, a) => s && a.indexOf(s) === i).join("  ")
                onClicked: root.accept(model.commandId)
                contentItem: RowLayout {
                    HnLabel {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        textFormat: Text.StyledText
                        rawText: {
                            const name = row.model.title
                            const matches = row.model.matchPositions
                            let result = ""
                            function escape(s) {
                                return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
                            }
                            if (row.model.category)
                                result = escape(row.model.category) + " · "
                            for (let i = 0; i < name.length; ++i) {
                                const ch = escape(name[i])
                                result += matches.indexOf(i) >= 0 ? "<b>" + ch + "</b>" : ch
                            }
                            return result
                        }
                    }
                    HnKeySequenceLabel {
                        text: row.hints
                        Layout.maximumWidth: row.width * 0.4
                        clip: true
                    }
                }
            }
        }
    }
}
