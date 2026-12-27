/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kwin as KWinComponents

/*
 * Encapsulates native KWin touchpad gesture recognition for all supported
 * multi-finger swipe and pinch gestures.
 *
 * Intentionally decoupled from action execution: consumers connect to
 * gestureDetected(gestureId, label) and gestureCancelled(gestureId, label).
 */
Item {
    id: root

    visible: false

    // Suppress back-to-back duplicate activations caused by driver/touchpad bounce.
    // KWin's own thresholds (SwipeGesture::s_minimumDelta = 200 and
    // PinchGesture::s_minimumScaleDelta = 0.2) bound maximum travel distance.
    property int debounceMs: 150

    // Normalized activation thresholds in [0.3, 1.0].
    // 1.0 preserves KWin's native release-time trigger (onActivated).
    // Values < 1.0 trigger early as soon as progress reaches the threshold
    // (once per gesture, latched until activated/cancelled).
    property real swipeThreshold: 1.0
    property real pinchThreshold: 1.0

    // Declarative gesture definitions (device, type, fingers, direction, id, label).
    // No actions are attached to gesture recognizers.
    readonly property var gestureDefinitions: [
        {
            id: "swipe-3-left",
            type: "swipe",
            fingers: 3,
            direction: KWinComponents.SwipeGestureHandler.Direction.Left,
            label: "Three-finger swipe left"
        },
        {
            id: "swipe-3-right",
            type: "swipe",
            fingers: 3,
            direction: KWinComponents.SwipeGestureHandler.Direction.Right,
            label: "Three-finger swipe right"
        },
        {
            id: "swipe-3-up",
            type: "swipe",
            fingers: 3,
            direction: KWinComponents.SwipeGestureHandler.Direction.Up,
            label: "Three-finger swipe up"
        },
        {
            id: "swipe-3-down",
            type: "swipe",
            fingers: 3,
            direction: KWinComponents.SwipeGestureHandler.Direction.Down,
            label: "Three-finger swipe down"
        },
        {
            id: "swipe-4-left",
            type: "swipe",
            fingers: 4,
            direction: KWinComponents.SwipeGestureHandler.Direction.Left,
            label: "Four-finger swipe left"
        },
        {
            id: "swipe-4-right",
            type: "swipe",
            fingers: 4,
            direction: KWinComponents.SwipeGestureHandler.Direction.Right,
            label: "Four-finger swipe right"
        },
        {
            id: "swipe-4-up",
            type: "swipe",
            fingers: 4,
            direction: KWinComponents.SwipeGestureHandler.Direction.Up,
            label: "Four-finger swipe up"
        },
        {
            id: "swipe-4-down",
            type: "swipe",
            fingers: 4,
            direction: KWinComponents.SwipeGestureHandler.Direction.Down,
            label: "Four-finger swipe down"
        },
        {
            id: "pinch-4-in",
            type: "pinch",
            fingers: 4,
            direction: KWinComponents.PinchGestureHandler.Direction.Contracting,
            label: "Four-finger pinch in"
        },
        {
            id: "pinch-4-out",
            type: "pinch",
            fingers: 4,
            direction: KWinComponents.PinchGestureHandler.Direction.Expanding,
            label: "Four-finger pinch out"
        }
    ]

    readonly property var swipeModel: _deduplicate("swipe")
    readonly property var pinchModel: _deduplicate("pinch")
    readonly property int registeredCount: swipeInstantiator.count + pinchInstantiator.count

    property var _lastActivatedById: ({})
    property real _lastAnyActivatedMs: 0
    property string _lastAnyActivatedId: ""

    signal gestureDetected(string gestureId, string label)
    signal gestureCancelled(string gestureId, string label)

    function _deduplicate(targetType) {
        const result = [];
        const seenKeys = {};

        for (let i = 0; i < gestureDefinitions.length; ++i) {
            const entry = gestureDefinitions[i];
            if (!entry || entry.type !== targetType) {
                continue;
            }
            const key = entry.type + ":" + entry.fingers + ":" + entry.direction;
            if (seenKeys[key]) {
                console.warn("KDE-gesture-plugin: Skipping duplicate gesture definition:", entry.id);
                continue;
            }
            seenKeys[key] = true;
            result.push(entry);
        }

        return result;
    }

    function _handleActivated(gestureId, label) {
        const now = Date.now();
        const lastForId = _lastActivatedById[gestureId] || 0;

        // Guard against duplicate bounce events for the same gesture.
        if (now - lastForId < debounceMs) {
            console.debug("KDE-gesture-plugin: Suppressed duplicate event for", label);
            return;
        }

        // Guard against two conflicting recognizers firing back-to-back within
        // the same physical gesture window.
        if (_lastAnyActivatedId !== "" && _lastAnyActivatedId !== gestureId
                && (now - _lastAnyActivatedMs < debounceMs)) {
            console.debug("KDE-gesture-plugin: Suppressed overlapping gesture:", label,
                          "after", _lastAnyActivatedId);
            return;
        }

        const updated = Object.assign({}, _lastActivatedById);
        updated[gestureId] = now;
        _lastActivatedById = updated;
        _lastAnyActivatedMs = now;
        _lastAnyActivatedId = gestureId;

        gestureDetected(gestureId, label);
    }

    function _handleCancelled(gestureId, label) {
        gestureCancelled(gestureId, label);
    }

    Instantiator {
        id: swipeInstantiator
        model: root.swipeModel

        delegate: KWinComponents.SwipeGestureHandler {
            required property var modelData
            property bool _firedEarly: false

            deviceType: KWinComponents.SwipeGestureHandler.Device.Touchpad
            fingerCount: modelData.fingers
            direction: modelData.direction

            onProgressChanged: {
                if (root.swipeThreshold < 1.0 && !_firedEarly && progress >= root.swipeThreshold) {
                    _firedEarly = true;
                    root._handleActivated(modelData.id, modelData.label);
                }
            }

            onActivated: {
                if (!_firedEarly) {
                    root._handleActivated(modelData.id, modelData.label);
                }
                _firedEarly = false;
            }

            onCancelled: {
                _firedEarly = false;
                root._handleCancelled(modelData.id, modelData.label);
            }
        }
    }

    Instantiator {
        id: pinchInstantiator
        model: root.pinchModel

        delegate: KWinComponents.PinchGestureHandler {
            required property var modelData
            property bool _firedEarly: false

            fingerCount: modelData.fingers
            direction: modelData.direction

            onProgressChanged: {
                if (root.pinchThreshold < 1.0 && !_firedEarly && progress >= root.pinchThreshold) {
                    _firedEarly = true;
                    root._handleActivated(modelData.id, modelData.label);
                }
            }

            onActivated: {
                if (!_firedEarly) {
                    root._handleActivated(modelData.id, modelData.label);
                }
                _firedEarly = false;
            }

            onCancelled: {
                _firedEarly = false;
                root._handleCancelled(modelData.id, modelData.label);
            }
        }
    }
}
