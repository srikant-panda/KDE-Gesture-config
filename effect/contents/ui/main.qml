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
        console.info("KDE-gesture-plugin: Plugin loaded");
    }

    Component.onDestruction: {
        console.info("KDE-gesture-plugin: Plugin unloaded");
    }

    KWinComponents.SwipeGestureHandler {
        deviceType: KWinComponents.SwipeGestureHandler.Device.Touchpad
        direction: KWinComponents.SwipeGestureHandler.Direction.Left
        fingerCount: 3

        onActivated: {
            console.info("KDE-gesture-plugin: Three-finger swipe left detected");
        }
    }

    KWinComponents.SwipeGestureHandler {
        deviceType: KWinComponents.SwipeGestureHandler.Device.Touchpad
        direction: KWinComponents.SwipeGestureHandler.Direction.Right
        fingerCount: 3

        onActivated: {
            console.info("KDE-gesture-plugin: Three-finger swipe right detected");
        }
    }
}
