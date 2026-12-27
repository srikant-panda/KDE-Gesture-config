/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kwin as KWinComponents

KWinComponents.SceneEffect {
    id: effect

    visible: false

    Component.onCompleted: {
        console.info("KDE-gesture-plugin: Plugin loaded (" + recognizers.registeredCount + " gesture recognizers registered)");
    }

    Component.onDestruction: {
        console.info("KDE-gesture-plugin: Plugin unloaded");
    }

    GestureRecognizerSet {
        id: recognizers

        onGestureDetected: (gestureId, label) => {
            console.info("KDE-gesture-plugin: " + label + " detected");
        }

        onGestureCancelled: (gestureId, label) => {
            console.debug("KDE-gesture-plugin: " + label + " cancelled");
        }
    }
}
