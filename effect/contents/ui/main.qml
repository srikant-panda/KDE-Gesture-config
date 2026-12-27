/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kwin as KWinComponents

KWinComponents.SceneEffect {
    id: effect

    visible: false
    property bool verboseCancelLogs: false

    Component.onCompleted: {
        console.info("KDE-gesture-plugin: Plugin loaded v0.3.0 ("
                     + recognizers.registeredCount + " gesture recognizers, "
                     + actionRegistry.mappingCount + " action mappings)");
    }

    Component.onDestruction: {
        console.info("KDE-gesture-plugin: Plugin unloaded");
    }

    ActionRegistry {
        id: actionRegistry
    }

    ActionExecutor {
        id: actionExecutor
        registry: actionRegistry
    }

    GestureRecognizerSet {
        id: recognizers

        onGestureDetected: (gestureId, label) => {
            console.info("KDE-gesture-plugin: " + label + " detected");
            actionExecutor.executeGesture(gestureId, label);
        }

        onGestureCancelled: (gestureId, label) => {
            if (effect.verboseCancelLogs) {
                console.debug("KDE-gesture-plugin: " + label + " cancelled");
            }
        }
    }
}
