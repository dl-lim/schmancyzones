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

    // Same colours as the drag overlay: configured palette, or the Plasma accent colour.
    readonly property var appearance: backend.settings
    readonly property color accentColour: appearance.useAccentColour ? palette.highlight : appearance.zoneHighlightColor
    readonly property color fillColour: appearance.useAccentColour ? Qt.lighter(palette.highlight, 1.3) : appearance.zoneColor
    readonly property color edgeColour: appearance.useAccentColour ? Qt.darker(palette.highlight, 1.5) : appearance.zoneBorderColor
    readonly property color handleColour: Qt.lighter(fillColour, 1.4) // light, so handles show on the dark preview

    function withAlpha(colour, alpha) {
        return Qt.rgba(colour.r, colour.g, colour.b, alpha)
    }

    component ZoneLabel: Column {
        property int number
        property int pixelWidth
        property int pixelHeight
        property real zoneWidth
        property real zoneHeight
        anchors.centerIn: parent
        spacing: 2
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: parent.number
            color: "white"
            font.pixelSize: Math.max(14, Math.min(parent.zoneWidth, parent.zoneHeight) / 6)
            font.bold: true
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: parent.zoneWidth > 70 && parent.zoneHeight > 50
            text: parent.pixelWidth + " × " + parent.pixelHeight
            color: "white"
            opacity: 0.85
            font.pixelSize: Math.max(10, Math.min(13, parent.zoneWidth / 9))
        }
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
            radius: 2
            color: selected ? canvas.withAlpha(canvas.accentColour, 0.75) : canvas.withAlpha(canvas.fillColour, canvas.hoverZone === modelData.index ? 0.45 : 0.3)
            border.color: canvas.withAlpha(canvas.edgeColour, canvas.hoverZone === modelData.index ? 0.7 : 0.35)
            border.width: 1

            ZoneLabel {
                number: modelData.index + 1
                pixelWidth: modelData.pixelWidth
                pixelHeight: modelData.pixelHeight
                zoneWidth: parent.width
                zoneHeight: parent.height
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

    // Split-in-half buttons on the zone under the pointer.
    Repeater {
        model: canvas.isGrid ? canvas.layoutData.zones : []
        delegate: Row {
            id: tools
            required property var modelData
            readonly property real zoneRight: (modelData.x + modelData.width) * canvas.width
            visible: (canvas.hoverZone === modelData.index || toolsHover.hovered) && !canvas.dragging
                     && modelData.width * canvas.width > 90 && modelData.height * canvas.height > 60
            x: zoneRight - width - 6
            y: modelData.y * canvas.height + 6
            spacing: 4
            z: 5

            HoverHandler { id: toolsHover }

            component HalfButton: Button {
                property bool verticalLine
                implicitWidth: 34
                implicitHeight: 26
                padding: 2
                ToolTip.visible: hovered
                ToolTip.delay: 300
                ToolTip.text: verticalLine ? "Split in half side by side" : "Split in half top and bottom"
                contentItem: Item {
                    // A box with a centre line showing the split.
                    Rectangle {
                        anchors.centerIn: parent
                        width: 18
                        height: 14
                        color: "transparent"
                        border.color: "white"
                        border.width: 1
                        radius: 1
                        Rectangle {
                            anchors.centerIn: parent
                            width: verticalLine ? 1 : parent.width
                            height: verticalLine ? parent.height : 1
                            color: "white"
                        }
                    }
                }
                background: Rectangle {
                    radius: 2
                    color: parent.down ? canvas.accentColour : canvas.withAlpha(canvas.accentColour, parent.hovered ? 0.9 : 0.6)
                }
            }

            // The backend call rebuilds this toolbar, destroying the button, so it must come last.
            HalfButton {
                verticalLine: true
                onClicked: {
                    const zone = tools.modelData.index
                    canvas.selection = []
                    backend.splitZoneHalf(zone, true)
                }
            }
            HalfButton {
                verticalLine: false
                onClicked: {
                    const zone = tools.modelData.index
                    canvas.selection = []
                    backend.splitZoneHalf(zone, false)
                }
            }
            Button {
                visible: (canvas.layoutData.zones || []).length > 1
                implicitWidth: 26
                implicitHeight: 26
                padding: 2
                ToolTip.visible: hovered
                ToolTip.delay: 300
                ToolTip.text: "Delete this zone (a neighbouring zone takes its space)"
                contentItem: Item {
                    // A cross.
                    Repeater {
                        model: [45, -45]
                        Rectangle {
                            required property int modelData
                            anchors.centerIn: parent
                            width: 14
                            height: 1.5
                            rotation: modelData
                            color: "white"
                        }
                    }
                }
                background: Rectangle {
                    radius: 2
                    color: parent.down ? "#a33a3a" : Qt.rgba(0.64, 0.23, 0.23, parent.hovered ? 0.95 : 0.6)
                }
                onClicked: {
                    const zone = tools.modelData.index
                    canvas.selection = []
                    backend.deleteZone(zone)
                }
            }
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
            color: handleArea.containsMouse || handleArea.pressed ? canvas.withAlpha(canvas.accentColour, 0.35) : "transparent"
            radius: 1

            Rectangle {
                anchors.centerIn: parent
                width: handle.vertical ? 3 : 32
                height: handle.vertical ? 32 : 3
                radius: 1
                color: canvas.handleColour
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
            radius: 2
            color: selected ? canvas.withAlpha(canvas.accentColour, 0.7) : canvas.withAlpha(canvas.fillColour, 0.35)
            border.color: canvas.withAlpha(canvas.edgeColour, selected ? 0.7 : 0.35)
            border.width: 1

            function commit() {
                backend.setCanvasZone(index, x / canvas.width, y / canvas.height, width / canvas.width, height / canvas.height)
            }

            ZoneLabel {
                // Live while dragging or resizing.
                readonly property var screen: backend.screens[backend.screenIndex] || ({ width: 1920, height: 1080 })
                number: zoneItem.index + 1
                pixelWidth: Math.round(zoneItem.width / canvas.width * screen.width)
                pixelHeight: Math.round(zoneItem.height / canvas.height * screen.height)
                zoneWidth: zoneItem.width
                zoneHeight: zoneItem.height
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
                radius: 1
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                color: canvas.handleColour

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
