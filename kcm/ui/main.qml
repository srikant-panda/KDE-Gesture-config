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
        title: i18n("Enable Custom Commands?")
        subtitle: i18n("Gestures mapped to 'Command' will launch local executables directly with your user privileges via kde-gesture-command-runner. Shell interpreters (sh/bash) and metacharacters (;, |, &&, $(), etc.) are blocked, and only commands saved in kwinrc are allowed.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel

        onAccepted: {
            kcm.allowCustomCommands = true;
        }

        onRejected: {
            allowCommandsSwitch.checked = false;
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            visible: !kcm.effectLoaded
            type: Kirigami.MessageType.Warning
            text: i18n("The KWin effect 'kde-gesture-plugin' is not currently loaded. Enable it in System Settings → Window Management → Desktop Effects (or run qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin).")
        }

        // General settings card
        Kirigami.AbstractCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 0

            contentItem: Kirigami.FormLayout {
                Layout.fillWidth: true
                wideMode: root.isWide

                QQC2.Switch {
                    Kirigami.FormData.label: i18n("Gesture engine:")
                    text: checked ? i18n("Enable gesture actions") : i18n("Gesture actions paused")
                    checked: kcm.pluginEnabled
                    onToggled: kcm.pluginEnabled = checked
                }

                QQC2.Switch {
                    id: allowCommandsSwitch
                    Kirigami.FormData.label: i18n("Custom commands:")
                    text: checked ? i18n("Allowed (strictly validated)") : i18n("Disabled (safer default)")
                    checked: kcm.allowCustomCommands
                    onToggled: {
                        if (checked && !kcm.allowCustomCommands) {
                            checked = false;
                            customCommandConfirmDialog.open();
                        } else if (!checked) {
                            kcm.allowCustomCommands = false;
                        }
                    }
                }

                QQC2.Label {
                    Kirigami.FormData.label: i18n("Config file:")
                    text: kcm.configPath + " [Effect-kde-gesture-plugin]"
                    font: Kirigami.Theme.smallFont
                    opacity: 0.75
                    wrapMode: Text.WrapAnywhere
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                }
            }
        }

        // Sensitivity & Thresholds section
        Kirigami.Heading {
            level: 3
            text: i18n("Sensitivity & Thresholds")
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
        }

        Kirigami.AbstractCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 0

            contentItem: ColumnLayout {
                spacing: Kirigami.Units.largeSpacing

                // Swipe threshold
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    RowLayout {
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: i18n("Swipe threshold")
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        QQC2.Label {
                            text: kcm.swipeThreshold + "%"
                            font.bold: true
                        }
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        from: 30
                        to: 100
                        stepSize: 5
                        value: kcm.swipeThreshold
                        onMoved: kcm.swipeThreshold = Math.round(value)
                    }
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                }

                // Pinch threshold
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    RowLayout {
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: i18n("Pinch threshold")
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        QQC2.Label {
                            text: kcm.pinchThreshold + "%"
                            font.bold: true
                        }
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        from: 30
                        to: 100
                        stepSize: 5
                        value: kcm.pinchThreshold
                        onMoved: kcm.pinchThreshold = Math.round(value)
                    }
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                }

                // Gesture debounce
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    RowLayout {
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: i18n("Gesture debounce")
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
                    text: i18n("Lower values trigger gestures earlier (percentage of KWin's built-in 200 px swipe / 0.2 pinch scale delta). 100% uses KWin's native release trigger. Hold gestures are not exposed by KWin 6.8.4's QML API.")
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Gesture mappings section
        Kirigami.Heading {
            level: 3
            text: i18n("Touchpad Gesture Mappings")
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

                onGestureModified: (idx, enabled, actionType, actionValue) => {
                    kcm.updateGesture(idx, enabled, actionType, actionValue);
                }
            }
        }
    }
}
