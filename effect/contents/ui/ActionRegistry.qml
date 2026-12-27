/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

/*
 * Declarative gesture-to-action mapping registry.
 *
 * Maps each gestureId emitted by GestureRecognizerSet to a structured
 * { actionType, actionValue } descriptor. Easily editable now and
 * structured to swap in KConfig/JSON-backed configuration in Phase 4.
 *
 * Supported actionType values:
 *   - "WindowManagement" : PreviousWindow | NextWindow | Minimize | Maximize
 *   - "KWinEffect"       : Overview | ShowDesktop | <kwin-effect-id>
 *   - "VirtualDesktop"   : Previous | Next
 */
QtObject {
    id: root

    readonly property string schemaVersion: "1.0"

    readonly property var mappings: [
        {
            gestureId: "swipe-3-left",
            actionType: "WindowManagement",
            actionValue: "PreviousWindow"
        },
        {
            gestureId: "swipe-3-right",
            actionType: "WindowManagement",
            actionValue: "NextWindow"
        },
        {
            gestureId: "swipe-3-up",
            actionType: "KWinEffect",
            actionValue: "Overview"
        },
        {
            gestureId: "swipe-3-down",
            actionType: "KWinEffect",
            actionValue: "ShowDesktop"
        },
        {
            gestureId: "swipe-4-left",
            actionType: "VirtualDesktop",
            actionValue: "Previous"
        },
        {
            gestureId: "swipe-4-right",
            actionType: "VirtualDesktop",
            actionValue: "Next"
        },
        {
            gestureId: "pinch-4-in",
            actionType: "WindowManagement",
            actionValue: "Minimize"
        },
        {
            gestureId: "pinch-4-out",
            actionType: "WindowManagement",
            actionValue: "Maximize"
        }
    ]

    readonly property var _lookup: _buildLookup()
    readonly property int mappingCount: Object.keys(_lookup).length

    function _buildLookup() {
        const map = {};
        for (let i = 0; i < mappings.length; ++i) {
            const entry = mappings[i];
            if (!entry || !entry.gestureId || !entry.actionType) {
                console.warn("KDE-gesture-plugin: Ignoring invalid action registry entry at index", i);
                continue;
            }
            if (map[entry.gestureId]) {
                console.warn("KDE-gesture-plugin: Duplicate action mapping for gestureId:", entry.gestureId);
                continue;
            }
            map[entry.gestureId] = entry;
        }
        return map;
    }

    function getAction(gestureId) {
        return _lookup[gestureId] || null;
    }
}
