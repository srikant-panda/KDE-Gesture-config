/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

Kirigami.AbstractCard {
    id: card

    required property int gestureIndex
    required property var gestureData
    required property bool engineEnabled
    required property bool commandsAllowed
    required property var actionTypes

    signal gestureModified(int index, bool enabled, string actionType, string actionValue)

    readonly property bool controlsActive: card.engineEnabled && enabledSwitch.checked
    readonly property bool isWide: card.width >= Kirigami.Units.gridUnit * 24
    readonly property string currentType: actionTypes[actionTypeCombo.currentIndex] || "WindowManagement"
    readonly property string commandError: currentType === "Command" && actionValueCombo.editText.trim().length > 0
        ? kcm.validateCommand(actionValueCombo.editText)
        : ""
    property var presetValues: []
    property bool _syncing: false

    function _syncFromModel() {
        _syncing = true;
        enabledSwitch.checked = Boolean(gestureData.enabled);
        const typeIdx = Math.max(0, actionTypes.indexOf(gestureData.actionType));
        actionTypeCombo.currentIndex = typeIdx;
        presetValues = kcm.actionValuesForType(gestureData.actionType);
        const targetValue = gestureData.actionValue || "";
        const valIdx = presetValues.indexOf(targetValue);
        actionValueCombo.currentIndex = valIdx;
        actionValueCombo.editText = targetValue;
        _syncing = false;
    }

    function _emitChange() {
        if (_syncing) {
            return;
        }
        const selectedType = actionTypes[actionTypeCombo.currentIndex] || "WindowManagement";
        const selectedValue = actionValueCombo.editText.trim();
        card.gestureModified(card.gestureIndex, enabledSwitch.checked, selectedType, selectedValue);
    }

    onGestureDataChanged: _syncFromModel()
    Component.onCompleted: _syncFromModel()

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        // Header: wraps switch cleanly underneath title on narrow widths
        GridLayout {
            Layout.fillWidth: true
            columns: card.isWide ? 2 : 1
            columnSpacing: Kirigami.Units.smallSpacing
            rowSpacing: Kirigami.Units.smallSpacing

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                spacing: 0

                QQC2.Label {
                    text: card.gestureData.label
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                QQC2.Label {
                    text: card.gestureData.category + "  •  " + card.gestureData.gestureId
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            QQC2.Switch {
                id: enabledSwitch
                text: checked ? i18n("Enabled") : i18n("Disabled")
                enabled: card.engineEnabled
                Layout.alignment: card.isWide ? Qt.AlignRight | Qt.AlignVCenter : Qt.AlignLeft
                onToggled: card._emitChange()
            }
        }

        // Action controls: 2-column grid on wide screens, stacked on narrow screens
        GridLayout {
            Layout.fillWidth: true
            columns: card.isWide ? 2 : 1
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.smallSpacing
            enabled: card.controlsActive

            QQC2.Label {
                text: i18n("Action type:")
                Layout.alignment: Qt.AlignVCenter
                Layout.minimumWidth: card.isWide ? Kirigami.Units.gridUnit * 7 : 0
            }

            QQC2.ComboBox {
                id: actionTypeCombo
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                model: card.actionTypes

                onActivated: {
                    if (card._syncing) {
                        return;
                    }
                    const newType = card.actionTypes[currentIndex];
                    card.presetValues = kcm.actionValuesForType(newType);
                    if (card.presetValues.length > 0 && card.presetValues.indexOf(actionValueCombo.editText) === -1) {
                        actionValueCombo.currentIndex = 0;
                        actionValueCombo.editText = card.presetValues[0];
                    }
                    card._emitChange();
                }
            }

            QQC2.Label {
                text: i18n("Action value:")
                Layout.alignment: Qt.AlignVCenter
                Layout.topMargin: card.isWide ? 0 : Kirigami.Units.smallSpacing
                Layout.minimumWidth: card.isWide ? Kirigami.Units.gridUnit * 7 : 0
            }

            QQC2.ComboBox {
                id: actionValueCombo
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                editable: true
                model: card.presetValues

                onActivated: {
                    if (card._syncing) {
                        return;
                    }
                    editText = textAt(currentIndex);
                    card._emitChange();
                }

                onEditTextChanged: {
                    card._emitChange();
                }
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            visible: card.currentType === "Command" && card.controlsActive && (!card.commandsAllowed || card.commandError.length > 0)
            type: card.commandError.length > 0 ? Kirigami.MessageType.Error : Kirigami.MessageType.Warning
            text: card.commandError.length > 0
                ? i18n("Invalid command: %1", card.commandError)
                : i18n("Custom commands are currently disabled globally. Turn on 'Custom commands' above and confirm the security prompt to allow execution.")
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            visible: Boolean(card.gestureData.builtInConflictWarning) && card.controlsActive
            type: Kirigami.MessageType.Information
            text: i18n("Note: KWin's built-in 3-finger horizontal swipe may also trigger alongside this gesture.")
        }
    }
}
