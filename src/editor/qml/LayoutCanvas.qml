// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

// Interactive preview of one layout. Geometry from the backend is normalised (0..1).
Item {
    id: canvas

    property var layoutData: ({})
    property var selection: []
    readonly property bool isGrid: layoutData.type === "grid"

    // Split preview for grids
    property int hoverZone: -1
    property point hoverPoint: Qt.point(0, 0)
    property bool hoverHorizontal: false

    // Drag selection for grids
    property int pressZone: -1
    property point pressPoint: Qt.point(0, 0)
    property bool dragging: false

    onLayoutDataChanged: {
        // Drop selections that no longer exist.
        const count = (layoutData.zones || []).length
        selection = selection.filter(z => z < count)
    }

    function zoneAtPixel(x, y) {
        return backend.zoneAt(x / width, y / height)
    }

    // ---- grid zones -------------------------------------------------------
    Repeater {
        model: canvas.isGrid ? canvas.layoutData.zones : []
        delegate: Rectangle {
            required property var modelData
            readonly property bool selected: canvas.selection.indexOf(modelData.index) !== -1
            x: modelData.x * canvas.width
            y: modelData.y * canvas.height
            width: modelData.width * canvas.width
            height: modelData.height * canvas.height
            radius: 4
            color: selected ? "#3d8ee6" : "#5b6b80"
            border.color: canvas.hoverZone === modelData.index ? "#ffffff" : "#9fb2c8"
            border.width: 2

            Label {
                anchors.centerIn: parent
                text: modelData.index + 1
                color: "white"
                font.pixelSize: Math.max(14, Math.min(parent.width, parent.height) / 5)
                font.bold: true
            }
        }
    }

    // Split line preview
    Rectangle {
        visible: canvas.isGrid && canvas.hoverZone >= 0 && !canvas.dragging
        readonly property var zone: canvas.hoverZone >= 0 && canvas.layoutData.zones ? canvas.layoutData.zones[canvas.hoverZone] : null
        color: "#ffffff"
        opacity: 0.8
        x: !zone ? 0 : canvas.hoverHorizontal ? zone.x * canvas.width : canvas.hoverPoint.x - 1
        y: !zone ? 0 : canvas.hoverHorizontal ? canvas.hoverPoint.y - 1 : zone.y * canvas.height
        width: !zone ? 0 : canvas.hoverHorizontal ? zone.width * canvas.width : 2
        height: !zone ? 0 : canvas.hoverHorizontal ? 2 : zone.height * canvas.height
    }

    MouseArea {
        anchors.fill: parent
        enabled: canvas.isGrid
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton

        onPositionChanged: (mouse) => {
            canvas.hoverZone = canvas.zoneAtPixel(mouse.x, mouse.y)
            canvas.hoverPoint = Qt.point(mouse.x, mouse.y)
            canvas.hoverHorizontal = (mouse.modifiers & Qt.ShiftModifier) !== 0
            if (pressed && canvas.pressZone >= 0) {
                const moved = Math.abs(mouse.x - canvas.pressPoint.x) + Math.abs(mouse.y - canvas.pressPoint.y)
                if (moved > 8) {
                    canvas.dragging = true
                    const zone = canvas.hoverZone
                    if (zone >= 0) {
                        canvas.selection = zone === canvas.pressZone ? [zone] : backend.zoneRange(canvas.pressZone, zone)
                    }
                }
            }
        }
        onExited: canvas.hoverZone = -1
        onPressed: (mouse) => {
            canvas.pressZone = canvas.zoneAtPixel(mouse.x, mouse.y)
            canvas.pressPoint = Qt.point(mouse.x, mouse.y)
            canvas.dragging = false
        }
        onReleased: (mouse) => {
            if (!canvas.dragging && canvas.pressZone >= 0) {
                const vertical = (mouse.modifiers & Qt.ShiftModifier) === 0
                if (backend.splitZone(canvas.pressZone, vertical, mouse.x / canvas.width, mouse.y / canvas.height)) {
                    canvas.selection = []
                }
            }
            canvas.dragging = false
            canvas.pressZone = -1
        }
    }

    // Divider handles: dragged locally, committed on release.
    Repeater {
        model: canvas.isGrid ? canvas.layoutData.dividers : []
        delegate: Rectangle {
            id: handle
            required property var modelData
            readonly property bool vertical: modelData.vertical
            property real dragPosition: modelData.position
            readonly property real thickness: 10

            x: vertical ? dragPosition * canvas.width - thickness / 2 : modelData.start * canvas.width
            y: vertical ? modelData.start * canvas.height : dragPosition * canvas.height - thickness / 2
            width: vertical ? thickness : (modelData.end - modelData.start) * canvas.width
            height: vertical ? (modelData.end - modelData.start) * canvas.height : thickness
            color: handleArea.containsMouse || handleArea.pressed ? "#ffd166" : "transparent"
            opacity: 0.9
            radius: 3

            Rectangle {
                anchors.centerIn: parent
                width: handle.vertical ? 4 : 36
                height: handle.vertical ? 36 : 4
                radius: 2
                color: "#ffd166"
            }

            MouseArea {
                id: handleArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: handle.vertical ? Qt.SplitHCursor : Qt.SplitVCursor
                onPositionChanged: (mouse) => {
                    if (!pressed) return
                    const p = mapToItem(canvas, mouse.x, mouse.y)
                    handle.dragPosition = Math.max(0, Math.min(1, handle.vertical ? p.x / canvas.width : p.y / canvas.height))
                }
                onReleased: backend.moveDivider(handle.vertical, handle.modelData.index, handle.dragPosition)
            }
        }
    }

    // ---- canvas zones -------------------------------------------------------
    Repeater {
        model: canvas.isGrid ? [] : canvas.layoutData.canvasZones
        delegate: Rectangle {
            id: zoneItem
            required property var modelData
            required property int index
            readonly property bool selected: canvas.selection.indexOf(index) !== -1

            x: modelData.x * canvas.width
            y: modelData.y * canvas.height
            width: modelData.width * canvas.width
            height: modelData.height * canvas.height
            z: selected ? 10 : index
            radius: 4
            color: selected ? "#3d8ee6" : "#5b6b80"
            opacity: 0.85
            border.color: "#9fb2c8"
            border.width: 2

            function commit() {
                backend.setCanvasZone(index, x / canvas.width, y / canvas.height, width / canvas.width, height / canvas.height)
            }

            Label {
                anchors.centerIn: parent
                text: zoneItem.index + 1
                color: "white"
                font.pixelSize: Math.max(14, Math.min(parent.width, parent.height) / 5)
                font.bold: true
            }

            MouseArea {
                anchors.fill: parent
                drag.target: zoneItem
                drag.minimumX: 0
                drag.minimumY: 0
                drag.maximumX: canvas.width - zoneItem.width
                drag.maximumY: canvas.height - zoneItem.height
                onPressed: canvas.selection = [zoneItem.index]
                onReleased: zoneItem.commit()
            }

            Rectangle {
                width: 16
                height: 16
                radius: 3
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                color: "#ffd166"

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.SizeFDiagCursor
                    property point origin
                    property size startSize
                    onPressed: (mouse) => {
                        canvas.selection = [zoneItem.index]
                        origin = mapToItem(canvas, mouse.x, mouse.y)
                        startSize = Qt.size(zoneItem.width, zoneItem.height)
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        const p = mapToItem(canvas, mouse.x, mouse.y)
                        zoneItem.width = Math.max(24, Math.min(canvas.width - zoneItem.x, startSize.width + p.x - origin.x))
                        zoneItem.height = Math.max(24, Math.min(canvas.height - zoneItem.y, startSize.height + p.y - origin.y))
                    }
                    onReleased: zoneItem.commit()
                }
            }
        }
    }
}
