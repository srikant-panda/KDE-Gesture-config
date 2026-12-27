/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

/*
 * Dynamic KConfig-backed gesture-to-action mapping registry.
 *
 * Reads configuration from KWin's native KConfigXT binding (effect.configuration,
 * backed by ~/.config/kwinrc group [Effect-kde-gesture-plugin] and
 * contents/config/main.xml). Falls back safely to Phase 3 defaults whenever
 * a configuration key is missing or invalid.
 *
 * Each gesture entry has:
 *   - gestureId   (string)
 *   - enabled     (bool)
 *   - actionType  (string): "WindowManagement" | "KWinEffect" | "VirtualDesktop"
 *   - actionValue (string)
 */
QtObject {
    id: root

    // Bound to SceneEffect.configuration (KConfigPropertyMap*)
    property var config: null

    readonly property int expectedSchemaVersion: 2
    readonly property var supportedActionTypes: ["WindowManagement", "KWinEffect", "VirtualDesktop", "SystemControl", "Shortcut", "Command"]

    // Phase 3 defaults (used as fallback if config is missing or invalid)
    readonly property var defaultMappings: [
        {
            gestureId: "swipe-3-left",
            configPrefix: "Swipe3Left",
            enabled: true,
            actionType: "WindowManagement",
            actionValue: "PreviousWindow"
        },
        {
            gestureId: "swipe-3-right",
            configPrefix: "Swipe3Right",
            enabled: true,
            actionType: "WindowManagement",
            actionValue: "NextWindow"
        },
        {
            gestureId: "swipe-3-up",
            configPrefix: "Swipe3Up",
            enabled: true,
            actionType: "KWinEffect",
            actionValue: "Overview"
        },
        {
            gestureId: "swipe-3-down",
            configPrefix: "Swipe3Down",
            enabled: true,
            actionType: "KWinEffect",
            actionValue: "ShowDesktop"
        },
        {
            gestureId: "swipe-4-left",
            configPrefix: "Swipe4Left",
            enabled: true,
            actionType: "VirtualDesktop",
            actionValue: "Next"
        },
        {
            gestureId: "swipe-4-right",
            configPrefix: "Swipe4Right",
            enabled: true,
            actionType: "VirtualDesktop",
            actionValue: "Previous"
        },
        {
            gestureId: "swipe-4-up",
            configPrefix: "Swipe4Up",
            enabled: true,
            actionType: "SystemControl",
            actionValue: "VolumeUp"
        },
        {
            gestureId: "swipe-4-down",
            configPrefix: "Swipe4Down",
            enabled: true,
            actionType: "SystemControl",
            actionValue: "VolumeDown"
        },
        {
            gestureId: "pinch-4-in",
            configPrefix: "Pinch4In",
            enabled: true,
            actionType: "WindowManagement",
            actionValue: "Minimize"
        },
        {
            gestureId: "pinch-4-out",
            configPrefix: "Pinch4Out",
            enabled: true,
            actionType: "WindowManagement",
            actionValue: "Maximize"
        }
    ]

    property bool pluginEnabled: true
    property bool allowCustomCommands: false
    property real swipeThreshold: 0.55
    property real pinchThreshold: 0.60
    property real swipe4VerticalThreshold: 0.50
    property int debounceMs: 150
    property var _lookup: ({})
    property int mappingCount: 0
    property int enabledCount: 0

    signal registryReloaded(int enabledCount, int totalCount, bool pluginEnabled)

    Component.onCompleted: {
        reloadFromConfig();
    }

    function _readBool(key, fallback) {
        if (!config || config[key] === undefined || config[key] === null) {
            return fallback;
        }
        const raw = config[key];
        if (typeof raw === "boolean") {
            return raw;
        }
        if (typeof raw === "string") {
            const lower = raw.trim().toLowerCase();
            if (lower === "true" || lower === "1") {
                return true;
            }
            if (lower === "false" || lower === "0") {
                return false;
            }
        }
        console.warn("KDE-gesture-plugin: Invalid bool for config key", key, "- using default:", fallback);
        return fallback;
    }

    function _readClampedInt(key, fallback, minVal, maxVal) {
        if (!config || config[key] === undefined || config[key] === null) {
            return fallback;
        }
        const parsed = parseInt(config[key], 10);
        if (isNaN(parsed)) {
            console.warn("KDE-gesture-plugin: Invalid integer for config key", key, "- using default:", fallback);
            return fallback;
        }
        return Math.max(minVal, Math.min(maxVal, parsed));
    }

    function _readString(key, fallback) {
        if (!config || config[key] === undefined || config[key] === null) {
            return fallback;
        }
        const val = String(config[key]).trim();
        return val.length > 0 ? val : fallback;
    }

    function _isValidActionType(actionType) {
        return supportedActionTypes.indexOf(actionType) !== -1;
    }

    function _buildDefaultLookup() {
        const map = {};
        for (let i = 0; i < defaultMappings.length; ++i) {
            const def = defaultMappings[i];
            map[def.gestureId] = {
                gestureId: def.gestureId,
                enabled: def.enabled,
                actionType: def.actionType,
                actionValue: def.actionValue
            };
        }
        return map;
    }

    function reloadFromConfig() {
        const map = _buildDefaultLookup();
        let globalEnabled = true;
        let commandsAllowed = false;
        let nextSwipeThreshold = 0.55;
        let nextPinchThreshold = 0.60;
        let nextSwipe4VerticalThreshold = 0.50;
        let nextDebounceMs = 150;

        if (config) {
            const schema = Number(config.SchemaVersion);
            if (!isNaN(schema) && schema > expectedSchemaVersion) {
                console.warn("KDE-gesture-plugin: Config SchemaVersion", schema,
                             "is newer than supported version", expectedSchemaVersion,
                             "- proceeding with best-effort read");
            }

            globalEnabled = _readBool("Enabled", true);
            commandsAllowed = _readBool("AllowCustomCommands", false);
            nextSwipeThreshold = _readClampedInt("SwipeThreshold", 55, 30, 100) / 100.0;
            nextPinchThreshold = _readClampedInt("PinchThreshold", 60, 30, 100) / 100.0;
            nextSwipe4VerticalThreshold = _readClampedInt("Swipe4VerticalThreshold", 50, 30, 100) / 100.0;
            nextDebounceMs = _readClampedInt("DebounceMs", 150, 50, 1000);

            // 1. Read structured per-gesture KConfigXT entries
            for (let i = 0; i < defaultMappings.length; ++i) {
                const def = defaultMappings[i];
                const prefix = def.configPrefix;

                const enabled = _readBool(prefix + "Enabled", def.enabled);
                let actionType = _readString(prefix + "ActionType", def.actionType);
                let actionValue = _readString(prefix + "ActionValue", def.actionValue);

                if (!_isValidActionType(actionType)) {
                    console.warn("KDE-gesture-plugin: Invalid actionType '" + actionType
                                 + "' for " + def.gestureId + " - falling back to default:",
                                 def.actionType, "(" + def.actionValue + ")");
                    actionType = def.actionType;
                    actionValue = def.actionValue;
                }

                map[def.gestureId] = {
                    gestureId: def.gestureId,
                    enabled: enabled,
                    actionType: actionType,
                    actionValue: actionValue
                };
            }

            // 2. Apply optional CustomMappings JSON overrides (future KCM / extensibility)
            const rawCustom = _readString("CustomMappings", "");
            if (rawCustom.length > 0) {
                try {
                    const parsed = JSON.parse(rawCustom);
                    if (!Array.isArray(parsed)) {
                        console.warn("KDE-gesture-plugin: CustomMappings must be a JSON array - ignoring");
                    } else {
                        for (let j = 0; j < parsed.length; ++j) {
                            const item = parsed[j];
                            if (!item || typeof item.gestureId !== "string" || item.gestureId.length === 0) {
                                console.warn("KDE-gesture-plugin: Skipping invalid CustomMappings entry at index", j);
                                continue;
                            }
                            if (!_isValidActionType(item.actionType) || typeof item.actionValue !== "string" || item.actionValue.trim().length === 0) {
                                console.warn("KDE-gesture-plugin: Skipping CustomMappings entry with invalid action:", item.gestureId);
                                continue;
                            }
                            map[item.gestureId] = {
                                gestureId: item.gestureId,
                                enabled: (item.enabled !== undefined) ? Boolean(item.enabled) : true,
                                actionType: item.actionType,
                                actionValue: item.actionValue.trim()
                            };
                        }
                    }
                } catch (err) {
                    console.warn("KDE-gesture-plugin: Failed to parse CustomMappings JSON - keeping KConfig/default mappings:", err);
                }
            }
        } else {
            console.warn("KDE-gesture-plugin: No KConfig object attached - using default mappings");
        }

        const keys = Object.keys(map);
        let active = 0;
        for (let k = 0; k < keys.length; ++k) {
            if (map[keys[k]].enabled) {
                active += 1;
            }
        }

        pluginEnabled = globalEnabled;
        allowCustomCommands = commandsAllowed;
        swipeThreshold = nextSwipeThreshold;
        pinchThreshold = nextPinchThreshold;
        swipe4VerticalThreshold = nextSwipe4VerticalThreshold;
        debounceMs = nextDebounceMs;
        _lookup = map;
        mappingCount = keys.length;
        enabledCount = active;

        registryReloaded(active, keys.length, globalEnabled);
    }

    function getAction(gestureId) {
        if (!pluginEnabled) {
            return null;
        }
        return _lookup[gestureId] || null;
    }
}
