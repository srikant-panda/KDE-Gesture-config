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
        actionRegistry.reloadFromConfig();
        console.info("KDE-gesture-plugin: Plugin loaded v1.0.0 ("
                     + recognizers.registeredCount + " gesture recognizers, "
                     + actionRegistry.enabledCount + "/" + actionRegistry.mappingCount
                     + " actions enabled, global=" + actionRegistry.pluginEnabled
                     + ", swipe=" + Math.round(actionRegistry.swipeThreshold * 100) + "%"
                     + ", pinch=" + Math.round(actionRegistry.pinchThreshold * 100) + "%"
                     + ", debounce=" + actionRegistry.debounceMs + "ms"
                     + ", commands=" + actionRegistry.allowCustomCommands + ")");
    }

    Component.onDestruction: {
        console.info("KDE-gesture-plugin: Plugin unloaded");
    }

    onConfigurationChanged: {
        actionRegistry.reloadFromConfig();
        console.info("KDE-gesture-plugin: Configuration reloaded ("
                     + actionRegistry.enabledCount + "/" + actionRegistry.mappingCount
                     + " actions enabled, global=" + actionRegistry.pluginEnabled
                     + ", swipe=" + Math.round(actionRegistry.swipeThreshold * 100) + "%"
                     + ", pinch=" + Math.round(actionRegistry.pinchThreshold * 100) + "%"
                     + ", debounce=" + actionRegistry.debounceMs + "ms"
                     + ", commands=" + actionRegistry.allowCustomCommands + ")");
    }

    ActionRegistry {
        id: actionRegistry
        config: effect.configuration
    }

    ActionExecutor {
        id: actionExecutor
        registry: actionRegistry
        debounceMs: actionRegistry.debounceMs
    }

    GestureRecognizerSet {
        id: recognizers
        debounceMs: actionRegistry.debounceMs
        swipeThreshold: actionRegistry.swipeThreshold
        pinchThreshold: actionRegistry.pinchThreshold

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
