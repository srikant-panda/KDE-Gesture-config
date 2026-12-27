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

    implicitWidth: Kirigami.Units.gridUnit * 40
    implicitHeight: Kirigami.Units.gridUnit * 34

    actions: [
        Kirigami.Action {
            icon.name: "edit-undo"
            text: i18n("Reset to Defaults")
            onTriggered: kcm.resetAllToDefaults()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: !kcm.effectLoaded
            type: Kirigami.MessageType.Warning
            text: i18n("The KWin effect 'kde-gesture-plugin' is not currently loaded. Enable it in System Settings → Window Management → Desktop Effects (or run qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin).")
        }

        Kirigami.FormLayout {
            Layout.fillWidth: true

            QQC2.Switch {
                Kirigami.FormData.label: i18n("Gesture engine:")
                text: checked ? i18n("Enable gesture actions") : i18n("Gesture actions paused")
                checked: kcm.pluginEnabled
                onToggled: kcm.pluginEnabled = checked
            }

            QQC2.Label {
                Kirigami.FormData.label: i18n("Config file:")
                text: kcm.configPath + " [Effect-kde-gesture-plugin]"
                font: Kirigami.Theme.smallFont
                opacity: 0.75
                wrapMode: Text.WrapAnywhere
                Layout.fillWidth: true
            }
        }

        Kirigami.Heading {
            level: 3
            text: i18n("Touchpad Gesture Mappings")
            Layout.topMargin: Kirigami.Units.smallSpacing
        }

        Repeater {
            model: kcm.gestures

            delegate: GestureCard {
                required property int index
                required property var modelData

                Layout.fillWidth: true
                gestureIndex: index
                gestureData: modelData
                engineEnabled: kcm.pluginEnabled
                actionTypes: kcm.actionTypes

                onGestureModified: (idx, enabled, actionType, actionValue) => {
                    kcm.updateGesture(idx, enabled, actionType, actionValue);
                }
            }
        }
    }
}
