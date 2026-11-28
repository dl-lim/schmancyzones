// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    readonly property var current: backend.current
    readonly property bool isGrid: current.type === "grid"

    RowLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 12

        // Layout list
        ColumnLayout {
            Layout.preferredWidth: 270
            Layout.fillHeight: true

            Label { text: "Layouts"; font.bold: true }

            Frame {
                Layout.fillWidth: true
                Layout.fillHeight: true
                padding: 0

                ListView {
                    id: list
                    anchors.fill: parent
                    clip: true
                    model: backend.layouts
                    currentIndex: backend.currentIndex
                    delegate: ItemDelegate {
                        required property var modelData
                        required property int index
                        width: ListView.view.width
                        highlighted: index === backend.currentIndex
                        onClicked: backend.currentIndex = index
                        contentItem: RowLayout {
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name
                                elide: Text.ElideRight
                            }
                            Label {
                                visible: modelData.isDefault || modelData.isPortraitDefault
                                text: modelData.isDefault && modelData.isPortraitDefault ? "default"
                                    : modelData.isDefault ? "landscape default" : "portrait default"
                                opacity: 0.6
                                font.pointSize: Qt.application.font.pointSize * 0.85
                            }
                            Label {
                                visible: modelData.quickKey >= 0
                                text: "key " + modelData.quickKey
                                opacity: 0.6
                                font.pointSize: Qt.application.font.pointSize * 0.85
                            }
                            Label {
                                text: modelData.zoneCount
                                opacity: 0.6
                            }
                        }
                    }
                }
            }

            RowLayout {
                Button {
                    text: "New…"
                    onClicked: newMenu.open()
                    Menu {
                        id: newMenu
                        MenuItem { text: "Columns"; onTriggered: backend.newLayout("columns", 3) }
                        MenuItem { text: "Rows"; onTriggered: backend.newLayout("rows", 3) }
                        MenuItem { text: "Grid"; onTriggered: backend.newLayout("grid", 4) }
                        MenuItem { text: "Priority grid"; onTriggered: backend.newLayout("priority", 3) }
                        MenuSeparator {}
                        MenuItem { text: "Canvas (free zones)"; onTriggered: backend.newLayout("canvas", 1) }
                        MenuItem { text: "Focus (stacked)"; onTriggered: backend.newLayout("focus", 3) }
                    }
                }
                Button { text: "Duplicate"; onClicked: backend.duplicateCurrent() }
                Button {
                    text: "Delete"
                    enabled: backend.layouts.length > 1
                    onClicked: backend.removeCurrent()
                }
            }
        }

        // Editor
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            GridLayout {
                Layout.fillWidth: true
                columns: 6
                rowSpacing: 4
                columnSpacing: 8

                Label { text: "Name" }
                TextField {
                    id: nameField
                    Layout.fillWidth: true
                    Layout.columnSpan: 3
                    text: page.current.name || ""
                    onEditingFinished: backend.setName(text)
                }
                Label { text: "Quick switch" }
                ComboBox {
                    id: quickKey
                    Layout.preferredWidth: 200
                    model: ["None", "Ctrl+Meta+Alt+0", "Ctrl+Meta+Alt+1", "Ctrl+Meta+Alt+2", "Ctrl+Meta+Alt+3", "Ctrl+Meta+Alt+4",
                            "Ctrl+Meta+Alt+5", "Ctrl+Meta+Alt+6", "Ctrl+Meta+Alt+7", "Ctrl+Meta+Alt+8", "Ctrl+Meta+Alt+9"]
                    currentIndex: (page.current.quickKey === undefined ? -1 : page.current.quickKey) + 1
                    onActivated: (index) => backend.setQuickKey(index - 1)
                }

                Label { text: "Spacing" }
                SpinBox {
                    from: 0; to: 200
                    value: page.current.spacing || 0
                    enabled: page.isGrid && page.current.showSpacing
                    editable: true
                    onValueModified: backend.setSpacing(value)
                }
                CheckBox {
                    text: "Gaps between zones"
                    enabled: page.isGrid
                    checked: !!page.current.showSpacing
                    onToggled: backend.setShowSpacing(checked)
                }
                Label {
                    text: "Span distance"
                    ToolTip.visible: radiusHover.hovered
                    ToolTip.text: "How close (in pixels) the cursor must be to a neighbouring zone for a drop to span both zones."
                    HoverHandler { id: radiusHover }
                }
                SpinBox {
                    from: 0; to: 300
                    value: page.current.sensitivityRadius || 0
                    editable: true
                    onValueModified: backend.setSensitivityRadius(value)
                }
                RowLayout {
                    Button {
                        text: "Landscape default"
                        checkable: true
                        checked: !!page.current.isDefault
                        enabled: !page.current.isDefault
                        ToolTip.visible: hovered
                        ToolTip.text: "Use this layout on landscape monitors that have no layout assigned"
                        onClicked: backend.makeDefault(false)
                    }
                    Button {
                        text: "Portrait default"
                        checkable: true
                        checked: !!page.current.isPortraitDefault
                        enabled: !page.current.isPortraitDefault
                        ToolTip.visible: hovered
                        ToolTip.text: "Use this layout on portrait monitors that have no layout assigned"
                        onClicked: backend.makeDefault(true)
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                opacity: 0.75
                text: page.isGrid
                    ? "Hover a zone and use its buttons to split it in half or delete it, or click anywhere in a zone to split it there (Shift+click for a horizontal line). Drag from one zone to another to select them, then Merge. Drag the handles between zones to resize. Sizes are in pixels on the selected monitor."
                    : "Drag zones to move them and drag the corner handle to resize. Zones may overlap."
            }

            // Preview, keeping the monitor's aspect ratio
            Item {
                id: previewArea
                Layout.fillWidth: true
                Layout.fillHeight: true

                readonly property real aspect: backend.previewAspect
                readonly property real fitWidth: Math.min(width, height * aspect)

                Rectangle {
                    anchors.centerIn: parent
                    width: previewArea.fitWidth
                    height: previewArea.fitWidth / previewArea.aspect
                    color: "#1f2733"
                    radius: 4

                    LayoutCanvas {
                        id: canvas
                        anchors.fill: parent
                        layoutData: page.current
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true

                Button {
                    visible: page.isGrid
                    text: canvas.selection.length > 1 ? "Merge " + canvas.selection.length + " zones" : "Merge"
                    enabled: canvas.selection.length > 1
                    onClicked: {
                        backend.mergeZones(canvas.selection)
                        canvas.selection = []
                    }
                }
                Button {
                    visible: !page.isGrid
                    text: "Add zone"
                    onClicked: canvas.selection = [backend.addCanvasZone()]
                }
                Button {
                    visible: !page.isGrid
                    text: "Delete zone"
                    enabled: canvas.selection.length === 1
                    onClicked: {
                        backend.removeCanvasZone(canvas.selection[0])
                        canvas.selection = []
                    }
                }

                Item { Layout.fillWidth: true }

                Label { text: "Monitor" }
                ComboBox {
                    id: screenBox
                    Layout.preferredWidth: 280
                    model: backend.screens
                    textRole: "description"
                    currentIndex: backend.screenIndex
                    onActivated: (index) => backend.screenIndex = index
                    displayText: {
                        const screen = backend.screens[backend.screenIndex]
                        return screen ? screen.name + " — " + (screen.description || "") : ""
                    }
                }
                CheckBox {
                    id: desktopOnly
                    text: "This virtual desktop only"
                }
                Button {
                    text: {
                        const screen = backend.screens[backend.screenIndex]
                        return screen && screen.layout === page.current.id ? "Applied to monitor" : "Apply to monitor"
                    }
                    onClicked: backend.applyToScreen(desktopOnly.checked)
                }
            }
        }
    }
}
