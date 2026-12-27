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

    signal gestureModified(string gestureId, bool enabled, string actionType, string actionValue)

    readonly property bool controlsActive: card.engineEnabled && enabledSwitch.checked
    readonly property bool isWide: card.width >= Kirigami.Units.gridUnit * 24
    readonly property string currentType: actionTypes[actionTypeCombo.currentIndex] || "WindowManagement"
    readonly property bool valueEditable: currentType === "Command"
    readonly property string commandError: currentType === "Command" && actionValueCombo.editText.trim().length > 0
        ? kcm.validateCommand(actionValueCombo.editText)
        : ""

    readonly property var friendlyTypeLabels: ({
        "WindowManagement": i18n("Window"),
        "KWinEffect": i18n("Desktop Effect"),
        "VirtualDesktop": i18n("Virtual Desktop"),
        "SystemControl": i18n("Volume / Brightness"),
        "Shortcut": i18n("Shortcut"),
        "Command": i18n("App / Command")
    })

    readonly property var displayActionTypes: {
        const list = [];
        for (let i = 0; i < actionTypes.length; ++i) {
            const key = actionTypes[i];
            list.push(friendlyTypeLabels[key] || key);
        }
        return list;
    }

    property var presetValues: []
    property bool _syncing: false

    function _syncFromModel() {
        _syncing = true;
        enabledSwitch.checked = Boolean(gestureData.enabled);
        const typeIdx = Math.max(0, actionTypes.indexOf(gestureData.actionType));
        actionTypeCombo.currentIndex = typeIdx;
        presetValues = kcm.actionValuesForGesture(gestureData.gestureId, gestureData.actionType);
        const targetValue = gestureData.actionValue || "";
        if (!card.valueEditable && targetValue.length > 0 && presetValues.indexOf(targetValue) === -1) {
            presetValues = [targetValue].concat(presetValues);
        }
        const valIdx = presetValues.indexOf(targetValue);
        if (valIdx >= 0) {
            actionValueCombo.currentIndex = valIdx;
        } else if (presetValues.length > 0 && !card.valueEditable) {
            actionValueCombo.currentIndex = 0;
        } else {
            actionValueCombo.currentIndex = -1;
        }
        actionValueCombo.editText = valIdx >= 0 ? targetValue : (card.valueEditable ? targetValue : (presetValues[0] || ""));
        _syncing = false;
    }

    function _emitChange() {
        if (_syncing) {
            return;
        }
        const selectedType = actionTypes[actionTypeCombo.currentIndex] || "WindowManagement";
        const selectedValue = (selectedType === "Command")
            ? actionValueCombo.editText.trim()
            : (actionValueCombo.currentText || "").trim();
        card.gestureModified(card.gestureData.gestureId, enabledSwitch.checked, selectedType, selectedValue);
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
                    text: card.gestureData.category
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            QQC2.Switch {
                id: enabledSwitch
                text: checked ? i18n("On") : i18n("Off")
                enabled: card.engineEnabled
                Layout.alignment: card.isWide ? Qt.AlignRight | Qt.AlignVCenter : Qt.AlignLeft
                onToggled: card._emitChange()
            }
        }

        // Action controls: click-only dropdowns (wheelEnabled: false)
        GridLayout {
            Layout.fillWidth: true
            columns: card.isWide ? 2 : 1
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.smallSpacing
            enabled: card.controlsActive

            QQC2.Label {
                text: i18n("Action:")
                Layout.alignment: Qt.AlignVCenter
                Layout.minimumWidth: card.isWide ? Kirigami.Units.gridUnit * 5 : 0
            }

            QQC2.ComboBox {
                id: actionTypeCombo
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                wheelEnabled: false
                model: card.displayActionTypes

                onActivated: {
                    if (card._syncing) {
                        return;
                    }
                    card._syncing = true;
                    const newType = card.actionTypes[currentIndex];
                    card.presetValues = kcm.actionValuesForGesture(card.gestureData.gestureId, newType);
                    if (card.presetValues.length > 0 && card.presetValues.indexOf(actionValueCombo.editText) === -1) {
                        actionValueCombo.currentIndex = 0;
                        actionValueCombo.editText = card.presetValues[0];
                    } else if (card.presetValues.length === 0) {
                        actionValueCombo.currentIndex = -1;
                        actionValueCombo.editText = "";
                    }
                    card._syncing = false;
                    card._emitChange();
                }
            }

            QQC2.Label {
                text: i18n("Do:")
                Layout.alignment: Qt.AlignVCenter
                Layout.topMargin: card.isWide ? 0 : Kirigami.Units.smallSpacing
                Layout.minimumWidth: card.isWide ? Kirigami.Units.gridUnit * 5 : 0
            }

            QQC2.ComboBox {
                id: actionValueCombo
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                wheelEnabled: false
                editable: card.valueEditable
                model: card.presetValues

                onActivated: {
                    if (card._syncing) {
                        return;
                    }
                    if (editable) {
                        editText = textAt(currentIndex);
                    }
                    card._emitChange();
                }

                onEditTextChanged: {
                    if (editable) {
                        card._emitChange();
                    }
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
                : i18n("Turn on 'Apps & commands' above to allow running this action.")
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            visible: Boolean(card.gestureData.builtInConflictWarning) && card.controlsActive && !kcm.overridePluginLoaded
            type: Kirigami.MessageType.Information
            text: i18n("KDE's built-in 3-finger swipe may also switch desktops until the override plugin is loaded (log out & back in once).")
        }
    }
}
