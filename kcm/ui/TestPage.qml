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
        const nextCounts = Object.assign({}, hitCounts);
        nextCounts[gestureId] = (nextCounts[gestureId] || 0) + 1;
        hitCounts = nextCounts;

        const nextTimes = Object.assign({}, lastTimes);
        nextTimes[gestureId] = timestamp;
        lastTimes = nextTimes;

        lastDetectedId = gestureId;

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
            visible: !kcm.effectLoaded
            type: Kirigami.MessageType.Warning
            text: i18n("The KWin effect 'kde-gesture-plugin' is not loaded. Load or enable it first to receive live gesture detections.")
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: kcm.effectLoaded
            type: kcm.testMonitoring ? Kirigami.MessageType.Positive : Kirigami.MessageType.Information
            text: kcm.testMonitoring
                ? i18n("Listening live to KWin gesture logs. Perform any supported multi-finger gesture on your touchpad.")
                : i18n("Monitoring paused. Click 'Start Listening' to resume live detection.")
        }

        Kirigami.Heading {
            level: 3
            text: i18n("Supported Gestures")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.smallSpacing

            Repeater {
                model: kcm.gestures

                delegate: Kirigami.AbstractCard {
                    required property var modelData
                    readonly property int count: testPage.hitCounts[modelData.gestureId] || 0
                    readonly property bool isLatest: testPage.lastDetectedId === modelData.gestureId

                    Layout.fillWidth: true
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
                            }
                        }
                    }
                }
            }
        }

        Kirigami.Heading {
            level: 3
            text: i18n("Recent Detections")
            Layout.topMargin: Kirigami.Units.smallSpacing
        }

        Kirigami.AbstractCard {
            Layout.fillWidth: true

            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing

                QQC2.Label {
                    visible: testPage.recentEvents.length === 0
                    text: i18n("No gestures detected yet.")
                    opacity: 0.7
                }

                Repeater {
                    model: testPage.recentEvents

                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true

                        QQC2.Label {
                            text: modelData.timestamp
                            font: Kirigami.Theme.smallFont
                            opacity: 0.7
                        }

                        QQC2.Label {
                            text: modelData.label + " (" + modelData.gestureId + ")"
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
