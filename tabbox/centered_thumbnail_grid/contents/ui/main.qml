/*
    SPDX-FileCopyrightText: 2026 Srikant Panda
    SPDX-FileCopyrightText: 2020 Chris Holland <zrenfire@gmail.com>
    SPDX-FileCopyrightText: 2023 Nate Graham <nate@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import org.kde.plasma.core as PlasmaCore
import org.kde.ksvg as KSvg
import org.kde.plasma.components as PlasmaComponents3
import org.kde.kwin as KWin
import org.kde.kirigami as Kirigami

/*
 * Centered Thumbnail Grid window switcher for KDE Plasma 6.
 * Mirrors Plasma's native Thumbnail Grid look and behavior, but horizontally
 * centers any incomplete bottom row (Windows-style pyramid balance) instead
 * of leaving an empty gap on the right.
 */
KWin.TabBoxSwitcher {
    id: tabBox

    Instantiator {
        active: tabBox.visible

        delegate: PlasmaCore.Dialog {
            location: PlasmaCore.Types.Floating
            visible: true
            flags: Qt.ToolTip | Qt.X11BypassWindowManagerHint
            x: tabBox.screenGeometry.x + tabBox.screenGeometry.width * 0.5 - dialogMainItem.width * 0.5
            y: tabBox.screenGeometry.y + tabBox.screenGeometry.height * 0.5 - dialogMainItem.height * 0.5

            mainItem: FocusScope {
                id: dialogMainItem

                focus: true

                readonly property int totalCount: tileRepeater.count
                readonly property real maxWidth: tabBox.screenGeometry.width * 0.9
                readonly property real maxHeight: tabBox.screenGeometry.height * 0.7
                readonly property real screenFactor: tabBox.screenGeometry.height > 0
                    ? tabBox.screenGeometry.width / tabBox.screenGeometry.height
                    : 16.0 / 9.0

                readonly property int iconSize: Kirigami.Units.iconSizes.huge
                readonly property int captionRowHeight: Kirigami.Units.gridUnit * 2
                readonly property int columnSpacing: Kirigami.Units.gridUnit
                readonly property real thumbnailWidth: Kirigami.Units.gridUnit * 16
                readonly property real thumbnailHeight: thumbnailWidth * (1.0 / screenFactor)
                readonly property real cellWidth: hoverItem.margins.left + thumbnailWidth + hoverItem.margins.right
                readonly property real cellHeight: hoverItem.margins.top + captionRowHeight + thumbnailHeight + hoverItem.margins.bottom

                readonly property int maxGridColumnsByWidth: Math.max(1, Math.floor(maxWidth / cellWidth))

                // Expose gridColumns / gridRows for live 2D gesture detection.
                property int gridColumns: {
                    if (totalCount <= 0) {
                        return 1;
                    }
                    const c = Math.min(totalCount, maxGridColumnsByWidth);
                    const residue = totalCount % c;
                    if (residue === 0 || c <= 1) {
                        return c;
                    }
                    return columnCountRecursion(c, c, c - residue);
                }

                property int gridRows: totalCount > 0 ? Math.ceil(totalCount / gridColumns) : 1
                readonly property real optimalWidth: cellWidth * gridColumns
                readonly property real optimalHeight: cellHeight * gridRows

                width: Math.min(Math.max(cellWidth, optimalWidth), maxWidth)
                height: Math.min(Math.max(cellHeight, optimalHeight), maxHeight)

                clip: true

                function columnCountRecursion(prevC, prevBestC, prevDiff) {
                    const c = prevC - 1;
                    if (c <= 0
                        || prevC * prevC <= totalCount + prevDiff
                        || maxHeight < Math.ceil(totalCount / c) * cellHeight) {
                        return prevBestC;
                    }
                    const residue = totalCount % c;
                    if (residue === 0) {
                        return c;
                    }
                    const diff = c - residue;
                    if (diff < prevDiff) {
                        return columnCountRecursion(c, c, diff);
                    }
                    return columnCountRecursion(c, prevBestC, diff);
                }

                function itemsInRow(row) {
                    return Math.min(gridColumns, Math.max(0, totalCount - row * gridColumns));
                }

                function rowOffsetX(row) {
                    const n = itemsInRow(row);
                    return (gridColumns - n) * cellWidth * 0.5;
                }

                function itemX(idx) {
                    const row = Math.floor(idx / gridColumns);
                    const col = idx % gridColumns;
                    return rowOffsetX(row) + col * cellWidth;
                }

                function itemY(idx) {
                    return Math.floor(idx / gridColumns) * cellHeight;
                }

                function moveVertical(targetRowDelta) {
                    const idx = tabBox.currentIndex;
                    if (idx < 0 || totalCount <= 1) {
                        return;
                    }
                    const curRow = Math.floor(idx / gridColumns);
                    const targetRow = curRow + targetRowDelta;
                    if (targetRow < 0 || targetRow >= gridRows) {
                        return; // Stop cleanly at top/bottom edge.
                    }

                    const curCenterX = itemX(idx) + cellWidth * 0.5;
                    const start = targetRow * gridColumns;
                    const end = Math.min(totalCount, start + gridColumns);
                    let bestIdx = start;
                    let bestDist = Math.abs((itemX(start) + cellWidth * 0.5) - curCenterX);
                    for (let i = start + 1; i < end; ++i) {
                        const dist = Math.abs((itemX(i) + cellWidth * 0.5) - curCenterX);
                        if (dist < bestDist) {
                            bestDist = dist;
                            bestIdx = i;
                        }
                    }
                    tabBox.currentIndex = bestIdx;
                }

                function ensureCurrentVisible() {
                    if (tabBox.currentIndex < 0 || totalCount <= 0) {
                        return;
                    }
                    const top = itemY(tabBox.currentIndex);
                    const bottom = top + cellHeight;
                    if (top < gridFlickable.contentY) {
                        gridFlickable.contentY = top;
                    } else if (bottom > gridFlickable.contentY + gridFlickable.height) {
                        gridFlickable.contentY = bottom - gridFlickable.height;
                    }
                }

                // Reference item solely to query theme hover frame margins.
                KSvg.FrameSvgItem {
                    id: hoverItem
                    imagePath: "widgets/viewitem"
                    prefix: "hover"
                    visible: false
                }

                Connections {
                    target: tabBox
                    function onCurrentIndexChanged() {
                        dialogMainItem.ensureCurrentVisible();
                    }
                }

                Flickable {
                    id: gridFlickable
                    anchors.fill: parent
                    contentWidth: width
                    contentHeight: gridContent.height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Item {
                        id: gridContent
                        width: gridFlickable.width
                        height: dialogMainItem.gridRows * dialogMainItem.cellHeight

                        // Single centered horizontal base offset when narrower than dialog width.
                        readonly property real baseOffsetX: Math.max(0, (width - dialogMainItem.optimalWidth) * 0.5)

                        // Native Plasma hover highlight tracking the active window tile.
                        KSvg.FrameSvgItem {
                            id: selectionHighlight
                            imagePath: "widgets/viewitem"
                            prefix: "hover"
                            visible: tabBox.currentIndex >= 0 && tabBox.currentIndex < dialogMainItem.totalCount
                            width: dialogMainItem.cellWidth
                            height: dialogMainItem.cellHeight
                            x: gridContent.baseOffsetX + (tabBox.currentIndex >= 0 ? dialogMainItem.itemX(tabBox.currentIndex) : 0)
                            y: tabBox.currentIndex >= 0 ? dialogMainItem.itemY(tabBox.currentIndex) : 0
                            z: 0
                        }

                        Repeater {
                            id: tileRepeater
                            model: tabBox.model

                            delegate: MouseArea {
                                id: tileItem
                                required property int index
                                required property var model

                                readonly property bool isCurrent: index === tabBox.currentIndex

                                width: dialogMainItem.cellWidth
                                height: dialogMainItem.cellHeight
                                x: gridContent.baseOffsetX + dialogMainItem.itemX(index)
                                y: dialogMainItem.itemY(index)
                                z: 1
                                hoverEnabled: true

                                Accessible.name: model.caption
                                Accessible.role: Accessible.ListItem

                                onClicked: {
                                    tabBox.model.activate(index);
                                }

                                ColumnLayout {
                                    id: columnLayout
                                    spacing: dialogMainItem.columnSpacing
                                    anchors.fill: parent
                                    anchors.leftMargin: hoverItem.margins.left * 2
                                    anchors.topMargin: hoverItem.margins.top * 2
                                    anchors.rightMargin: hoverItem.margins.right * 2
                                    anchors.bottomMargin: hoverItem.margins.bottom * 2

                                    Item {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true

                                        KWin.WindowThumbnail {
                                            anchors.fill: parent
                                            wId: tileItem.model.windowId
                                        }

                                        Kirigami.Icon {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            anchors.verticalCenter: parent.bottom
                                            anchors.verticalCenterOffset: Math.round(-dialogMainItem.iconSize / 4)
                                            width: dialogMainItem.iconSize
                                            height: dialogMainItem.iconSize
                                            source: tileItem.model.icon
                                        }

                                        PlasmaComponents3.Button {
                                            id: closeButton
                                            anchors {
                                                right: parent.right
                                                top: parent.top
                                                rightMargin: -columnLayout.anchors.rightMargin
                                                topMargin: -columnLayout.anchors.topMargin
                                            }
                                            visible: tileItem.model.closeable
                                                && typeof tabBox.model.close !== "undefined"
                                                && (tileItem.containsMouse
                                                    || closeButton.hovered
                                                    || tileItem.isCurrent
                                                    || Kirigami.Settings.tabletMode
                                                    || Kirigami.Settings.hasTransientTouchInput)
                                            icon.name: "window-close-symbolic"
                                            onClicked: {
                                                tabBox.model.close(tileItem.index);
                                            }
                                        }
                                    }

                                    PlasmaComponents3.Label {
                                        Layout.fillWidth: true
                                        text: tileItem.model.caption
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }

                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.largeSpacing * 2
                    icon.source: "edit-none"
                    text: i18ndc("kwin", "@info:placeholder no entries in the task switcher", "No open windows")
                    visible: dialogMainItem.totalCount === 0
                }

                Keys.onPressed: (event) => {
                    const idx = tabBox.currentIndex;
                    if (dialogMainItem.totalCount <= 0 || idx < 0) {
                        return;
                    }
                    const row = Math.floor(idx / dialogMainItem.gridColumns);
                    const col = idx % dialogMainItem.gridColumns;
                    const countInRow = dialogMainItem.itemsInRow(row);

                    if (event.key === Qt.Key_Left) {
                        if (col > 0) {
                            tabBox.currentIndex = idx - 1;
                        }
                    } else if (event.key === Qt.Key_Right) {
                        if (col + 1 < countInRow) {
                            tabBox.currentIndex = idx + 1;
                        }
                    } else if (event.key === Qt.Key_Up) {
                        dialogMainItem.moveVertical(-1);
                    } else if (event.key === Qt.Key_Down) {
                        dialogMainItem.moveVertical(1);
                    } else {
                        return;
                    }
                    event.accepted = true;
                }
            }

            onSceneGraphError: () => {
                // Intentionally blank to avoid qFatal on graphics reset.
            }
        }
    }
}
