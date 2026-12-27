/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

Kirigami.ScrollablePage {
    id: testPage

    title: i18n("Test Gestures")

    readonly property bool isWide: testPage.width >= Kirigami.Units.gridUnit * 32

    property var hitCounts: ({})
    property var lastTimes: ({})
    property string lastDetectedId: ""
    property var recentEvents: []

    function clearResults() {
        hitCounts = ({});
        lastTimes = ({});
        lastDetectedId = "";
        recentEvents = [];
    }

    function recordDetection(gestureId, label, timestamp) {
        const cardId = (gestureId === "swipe-4-up" || gestureId === "swipe-4-down")
            ? "swipe-4-vertical"
            : gestureId;

        const nextCounts = Object.assign({}, hitCounts);
        nextCounts[cardId] = (nextCounts[cardId] || 0) + 1;
        hitCounts = nextCounts;

        const nextTimes = Object.assign({}, lastTimes);
        nextTimes[cardId] = timestamp;
        lastTimes = nextTimes;

        lastDetectedId = cardId;

        const nextEvents = [{ gestureId: gestureId, label: label, timestamp: timestamp }].concat(recentEvents);
        recentEvents = nextEvents.slice(0, 20);
    }

    actions: [
        Kirigami.Action {
            icon.name: kcm.testMonitoring ? "media-playback-stop" : "media-playback-start"
            text: kcm.testMonitoring ? i18n("Stop Listening") : i18n("Start Listening")
            onTriggered: {
                if (kcm.testMonitoring) {
                    kcm.stopGestureMonitor();
                } else {
                    kcm.startGestureMonitor();
                }
            }
        },
        Kirigami.Action {
            icon.name: "edit-clear-history"
            text: i18n("Clear")
            onTriggered: testPage.clearResults()
        }
    ]

    Connections {
        target: kcm

        function onTestGestureDetected(gestureId, label, timestamp) {
            testPage.recordDetection(gestureId, label, timestamp);
        }
    }

    Component.onCompleted: {
        kcm.refreshEffectStatus();
        if (kcm.effectLoaded) {
            kcm.startGestureMonitor();
        }
    }

    Component.onDestruction: {
        kcm.stopGestureMonitor();
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            visible: !kcm.effectLoaded
            type: Kirigami.MessageType.Warning
            text: i18n("The KWin effect 'kde-gesture-plugin' is not loaded. Load or enable it first to receive live gesture detections.")
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            visible: kcm.effectLoaded
            type: kcm.testMonitoring ? Kirigami.MessageType.Positive : Kirigami.MessageType.Information
            text: kcm.testMonitoring
                ? i18n("Listening live to KWin gesture logs. Perform any supported multi-finger gesture on your touchpad.")
                : i18n("Monitoring paused. Click 'Start Listening' to resume live detection.")
        }

        Kirigami.Heading {
            level: 3
            text: i18n("Supported Gestures")
            Layout.fillWidth: true
        }

        GridLayout {
            Layout.fillWidth: true
            columns: testPage.isWide ? 2 : 1
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.smallSpacing

            Repeater {
                model: kcm.gestures

                delegate: Kirigami.AbstractCard {
                    required property var modelData
                    readonly property int count: testPage.hitCounts[modelData.gestureId] || 0
                    readonly property bool isLatest: testPage.lastDetectedId === modelData.gestureId

                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    highlighted: isLatest

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing

                        Kirigami.Icon {
                            source: isLatest ? "emblem-checked" : (count > 0 ? "dialog-ok-apply" : "input-touchpad")
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            spacing: 0

                            QQC2.Label {
                                text: modelData.label
                                font.bold: isLatest
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            QQC2.Label {
                                text: count > 0
                                    ? i18np("Detected %1 time (last: %2)", "Detected %1 times (last: %2)", count, testPage.lastTimes[modelData.gestureId] || "")
                                    : i18n("Waiting for gesture…")
                                font: Kirigami.Theme.smallFont
                                opacity: 0.75
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }

        Kirigami.Heading {
            level: 3
            text: i18n("Recent Detections")
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
        }

        Kirigami.AbstractCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 0

            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing

                QQC2.Label {
                    visible: testPage.recentEvents.length === 0
                    text: i18n("No gestures detected yet.")
                    opacity: 0.7
                    Layout.fillWidth: true
                }

                Repeater {
                    model: testPage.recentEvents

                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing

                        QQC2.Label {
                            text: modelData.timestamp
                            font: Kirigami.Theme.smallFont
                            opacity: 0.7
                        }

                        QQC2.Label {
                            text: modelData.label + " (" + modelData.gestureId + ")"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
