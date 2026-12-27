/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kwin as KWinComponents

/*
 * Executes mapped desktop actions in response to gestureDetected signals
 * using native, safe KWin/Plasma D-Bus interfaces (no raw input simulation
 * and no arbitrary shell execution).
 */
Item {
    id: root

    visible: false

    required property ActionRegistry registry

    // Executor-level debounce per gesture group (e.g. swipe-3-h, swipe-3-v,
    // swipe-4-h, swipe-4-v, pinch-4) so bouncy repeats in the same group are
    // blocked without delaying a different gesture type.
    property int debounceMs: 150

    property var _lastExecutedByGroup: ({})

    // Verified org.kde.kglobalaccel (/component/kwin) shortcut names on Plasma 6.8.4.
    readonly property var _windowShortcuts: ({
        "PreviousWindow": "Walk Through Windows (Reverse)",
        "NextWindow": "Walk Through Windows",
        "Minimize": "Window Minimize",
        "Maximize": "Window Maximize",
        "Close": "Window Close"
    })

    readonly property var _systemShortcuts: ({
        "VolumeUp": { component: "kmix", shortcut: "increase_volume" },
        "VolumeDown": { component: "kmix", shortcut: "decrease_volume" },
        "VolumeMute": { component: "kmix", shortcut: "mute" },
        "BrightnessUp": { component: "org_kde_powerdevil", shortcut: "Increase Screen Brightness" },
        "BrightnessDown": { component: "org_kde_powerdevil", shortcut: "Decrease Screen Brightness" }
    })

    readonly property var _desktopShortcuts: ({
        "Previous": "Switch to Previous Desktop",
        "Next": "Switch to Next Desktop"
    })

    // Overview and Show Desktop are toggled via KWin's global shortcuts rather than
    // org.kde.kwin.Effects.toggleEffect (which loads/unloads an effect plugin instead
    // of activating its UI state).
    readonly property var _effectShortcuts: ({
        "Overview": "Overview",
        "ShowDesktop": "Show Desktop"
    })

    Component {
        id: dbusCallComponent

        KWinComponents.DBusCall {
            property string description: ""

            onFinished: {
                destroy();
            }

            onFailed: {
                console.warn("KDE-gesture-plugin: D-Bus call failed for", description,
                             "(" + service + " " + path + " " + dbusInterface + "." + method + ")");
                destroy();
            }
        }
    }

    function _debounceGroupFor(gestureId) {
        if (gestureId === "swipe-3-left" || gestureId === "swipe-3-right") {
            return "swipe-3-h";
        }
        if (gestureId === "swipe-3-up" || gestureId === "swipe-3-down") {
            return "swipe-3-v";
        }
        if (gestureId === "swipe-4-left" || gestureId === "swipe-4-right") {
            return "swipe-4-h";
        }
        if (gestureId === "swipe-4-up" || gestureId === "swipe-4-down") {
            return "swipe-4-v";
        }
        if (gestureId === "pinch-4-in" || gestureId === "pinch-4-out") {
            return "pinch-4";
        }
        return gestureId;
    }

    function executeGesture(gestureId, gestureLabel) {
        if (!registry) {
            console.warn("KDE-gesture-plugin: ActionRegistry is not configured");
            return;
        }

        const action = registry.getAction(gestureId);
        if (!action) {
            if (!registry.pluginEnabled) {
                console.info("KDE-gesture-plugin: Plugin execution disabled by configuration; ignoring", gestureLabel);
            } else {
                console.warn("KDE-gesture-plugin: No action mapped for gesture:", gestureId, "(" + gestureLabel + ")");
            }
            return;
        }

        if (action.enabled === false) {
            console.info("KDE-gesture-plugin: Gesture", gestureId, "is disabled by configuration; ignoring", gestureLabel);
            return;
        }

        const groupKey = _debounceGroupFor(gestureId);
        const now = Date.now();
        const lastMs = _lastExecutedByGroup[groupKey] || 0;
        if (now - lastMs < debounceMs) {
            console.debug("KDE-gesture-plugin: Debounced duplicate execution for", gestureLabel, "(group:", groupKey + ")");
            return;
        }

        const updated = Object.assign({}, _lastExecutedByGroup);
        updated[groupKey] = now;
        _lastExecutedByGroup = updated;

        const actionType = action.actionType;
        const actionValue = action.actionValue;
        console.info("KDE-gesture-plugin: Executing " + actionType + " (" + actionValue + ") for " + gestureLabel);

        try {
            if (actionType === "WindowManagement") {
                _executeWindowManagement(actionValue, gestureLabel);
            } else if (actionType === "VirtualDesktop") {
                _executeVirtualDesktop(actionValue, gestureLabel);
            } else if (actionType === "SystemControl") {
                _executeSystemControl(actionValue, gestureLabel);
            } else if (actionType === "KWinEffect") {
                _executeKWinEffect(actionValue, gestureLabel);
            } else if (actionType === "Shortcut") {
                _invokeKWinShortcut(actionValue, "Shortcut(" + actionValue + ") [" + gestureLabel + "]");
            } else if (actionType === "Command") {
                _executeCommand(gestureId, gestureLabel);
            } else {
                console.warn("KDE-gesture-plugin: Unsupported actionType:", actionType, "for", gestureLabel);
            }
        } catch (err) {
            console.warn("KDE-gesture-plugin: Error executing", actionType, "(" + actionValue + ") for",
                         gestureLabel + ":", err);
        }
    }

    function _executeWindowManagement(value, label) {
        const shortcut = _windowShortcuts[value];
        if (!shortcut) {
            console.warn("KDE-gesture-plugin: Unsupported WindowManagement value:", value, "for", label);
            return;
        }
        _invokeKWinShortcut(shortcut, "WindowManagement(" + value + ") [" + label + "]");
    }

    function _executeVirtualDesktop(value, label) {
        const shortcut = _desktopShortcuts[value];
        if (!shortcut) {
            console.warn("KDE-gesture-plugin: Unsupported VirtualDesktop value:", value, "for", label);
            return;
        }
        _invokeKWinShortcut(shortcut, "VirtualDesktop(" + value + ") [" + label + "]");
    }

    function _executeSystemControl(value, label) {
        const entry = _systemShortcuts[value];
        if (!entry) {
            console.warn("KDE-gesture-plugin: Unsupported SystemControl value:", value, "for", label);
            return;
        }
        _invokeDBus(
            "org.kde.kglobalaccel",
            "/component/" + entry.component,
            "org.kde.kglobalaccel.Component",
            "invokeShortcut",
            [entry.shortcut],
            "SystemControl(" + value + ") [" + label + "]"
        );
    }

    function _executeKWinEffect(value, label) {
        const shortcut = _effectShortcuts[value];
        if (shortcut) {
            _invokeKWinShortcut(shortcut, "KWinEffect(" + value + ") [" + label + "]");
            return;
        }

        // Fallback for toggleable KWin effect plugins addressed by plugin ID
        if (typeof value === "string" && value.length > 0) {
            _invokeDBus(
                "org.kde.KWin",
                "/Effects",
                "org.kde.kwin.Effects",
                "toggleEffect",
                [value],
                "KWinEffect.toggleEffect(" + value + ") [" + label + "]"
            );
            return;
        }

        console.warn("KDE-gesture-plugin: Unsupported KWinEffect value:", value, "for", label);
    }

    function _executeCommand(gestureId, label) {
        if (!registry.allowCustomCommands) {
            console.warn("KDE-gesture-plugin: Custom command execution disabled (AllowCustomCommands=false); ignoring", label);
            return;
        }
        // Only send the gestureId over D-Bus; the command runner re-reads kwinrc
        // itself and validates strictly with no shell interpreter.
        _invokeDBus(
            "org.kde.gestureplugin.CommandRunner",
            "/CommandRunner",
            "org.kde.gestureplugin.CommandRunner",
            "ExecuteGestureCommand",
            [gestureId],
            "Command(" + gestureId + ") [" + label + "]"
        );
    }

    function _invokeKWinShortcut(shortcutName, description) {
        _invokeDBus(
            "org.kde.kglobalaccel",
            "/component/kwin",
            "org.kde.kglobalaccel.Component",
            "invokeShortcut",
            [shortcutName],
            description
        );
    }

    function _invokeDBus(service, path, dbusInterface, method, args, description) {
        const callObj = dbusCallComponent.createObject(root, {
            service: service,
            path: path,
            dbusInterface: dbusInterface,
            method: method,
            arguments: args,
            description: description
        });

        if (!callObj) {
            console.warn("KDE-gesture-plugin: Failed to allocate DBusCall for", description);
            return;
        }

        callObj.call();
    }
}
