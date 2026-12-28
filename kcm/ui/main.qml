/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

KCM.SimpleKCM {
    id: root

    implicitWidth: Kirigami.Units.gridUnit * 36
    implicitHeight: Kirigami.Units.gridUnit * 36

    // Narrow vs wide breakpoint used for responsive stacking
    readonly property bool isWide: root.width >= Kirigami.Units.gridUnit * 28

    actions: [
        Kirigami.Action {
            icon.name: "input-touchpad"
            text: i18n("Test Gestures")
            onTriggered: kcm.push("TestPage.qml")
        },
        Kirigami.Action {
            icon.name: "edit-undo"
            text: i18n("Reset to Defaults")
            onTriggered: kcm.resetAllToDefaults()
        }
    ]

    Kirigami.PromptDialog {
        id: customCommandConfirmDialog
        parent: QQC2.Overlay.overlay
        anchors.centerIn: parent
        modal: true
        preferredWidth: Kirigami.Units.gridUnit * 22
        title: i18n("Allow Apps & Commands?")
        subtitle: i18n("Gestures set to 'App / Command' will open the chosen app directly. Only commands saved in your settings are allowed, and shell tricks (like ;, |, or bash) are blocked.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel

        onAccepted: {
            kcm.allowCustomCommands = true;
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            visible: !kcm.effectLoaded
            type: Kirigami.MessageType.Warning
            text: i18n("The plugin is not active yet. Turn on 'KDE Gesture Plugin' under System Settings → Window Management → Desktop Effects.")
        }

        // General settings card
        Kirigami.AbstractCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 0

            contentItem: Kirigami.FormLayout {
                Layout.fillWidth: true
                wideMode: root.isWide

                QQC2.Switch {
                    Kirigami.FormData.label: i18n("Touchpad gestures:")
                    text: checked ? i18n("On") : i18n("Paused")
                    checked: kcm.pluginEnabled
                    onToggled: kcm.pluginEnabled = checked
                }

                QQC2.Switch {
                    id: allowCommandsSwitch
                    Kirigami.FormData.label: i18n("Apps & commands:")
                    text: checked ? i18n("Allowed") : i18n("Off")
                    checked: kcm.allowCustomCommands
                    onToggled: {
                        if (!kcm.allowCustomCommands) {
                            allowCommandsSwitch.checked = Qt.binding(() => kcm.allowCustomCommands);
                            customCommandConfirmDialog.open();
                        } else {
                            kcm.allowCustomCommands = false;
                        }
                    }
                }
            }
        }

        // Feel & Timing section (friendly names for thresholds and debounce)
        Kirigami.Heading {
            level: 3
            text: i18n("Feel & Timing")
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
        }

        Kirigami.AbstractCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 0

            contentItem: ColumnLayout {
                spacing: Kirigami.Units.largeSpacing

                // Swipe sensitivity (higher = faster / shorter swipe)
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    RowLayout {
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: i18n("Swipe sensitivity")
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        QQC2.Label {
                            text: Math.round(((100 - kcm.swipeThreshold) / 70.0) * 100) + "%"
                            font.bold: true
                        }
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        wheelEnabled: false
                        from: 0
                        to: 100
                        stepSize: 5
                        value: Math.round(((100 - kcm.swipeThreshold) / 70.0) * 100)
                        onMoved: kcm.swipeThreshold = Math.round(100 - (value * 0.7))
                    }
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                }

                // Pinch sensitivity (higher = faster / smaller pinch)
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    RowLayout {
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: i18n("Pinch sensitivity")
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        QQC2.Label {
                            text: Math.round(((100 - kcm.pinchThreshold) / 70.0) * 100) + "%"
                            font.bold: true
                        }
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        wheelEnabled: false
                        from: 0
                        to: 100
                        stepSize: 5
                        value: Math.round(((100 - kcm.pinchThreshold) / 70.0) * 100)
                        onMoved: kcm.pinchThreshold = Math.round(100 - (value * 0.7))
                    }
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                }

                // Task switcher sensitivity (higher = faster stepping between windows)
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    RowLayout {
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: i18n("Task switcher sensitivity")
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        QQC2.Label {
                            text: Math.round(((100 - kcm.taskSwitcherThreshold) / 70.0) * 100) + "%"
                            font.bold: true
                        }
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        wheelEnabled: false
                        from: 0
                        to: 100
                        stepSize: 5
                        value: Math.round(((100 - kcm.taskSwitcherThreshold) / 70.0) * 100)
                        onMoved: kcm.taskSwitcherThreshold = Math.round(100 - (value * 0.7))
                    }
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                }

                // Repeat delay
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    RowLayout {
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: i18n("Repeat delay")
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        QQC2.Label {
                            text: kcm.debounceMs + " ms"
                            font.bold: true
                        }
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        wheelEnabled: false
                        from: 50
                        to: 1000
                        stepSize: 25
                        value: kcm.debounceMs
                        onMoved: kcm.debounceMs = Math.round(value)
                    }
                }

                QQC2.Label {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    text: i18n("Higher sensitivity triggers gestures faster with less finger movement. Repeat delay applies only within the same gesture group (e.g. left/right or in/out).")
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Gesture mappings section
        Kirigami.Heading {
            level: 3
            text: i18n("Gestures")
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
        }

        Repeater {
            model: kcm.gestures

            delegate: GestureCard {
                required property int index
                required property var modelData

                Layout.fillWidth: true
                Layout.preferredWidth: 0
                gestureIndex: index
                gestureData: modelData
                engineEnabled: kcm.pluginEnabled
                commandsAllowed: kcm.allowCustomCommands
                actionTypes: kcm.actionTypes

                onGestureModified: (gestureId, enabled, actionType, actionValue) => {
                    kcm.updateGestureById(gestureId, enabled, actionType, actionValue);
                }
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            text: i18n("Saved in %1", kcm.configPath)
            font: Kirigami.Theme.smallFont
            opacity: 0.55
            wrapMode: Text.WrapAnywhere
            Layout.topMargin: Kirigami.Units.smallSpacing
        }
    }
}
