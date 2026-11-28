// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

Window {
    id: root

    // Set from C++. Zone geometry is relative to this window.
    property var zones: []           // [{x, y, width, height, index}]
    property var highlightedIndices: []
    property var target: null        // {x, y, width, height} of the drop target, or null
    property string label: ""
    property color zoneColor: "#AACDFF"
    property color borderColor: "#FFFFFF"
    property color highlightColor: "#008CFF"
    property color numberColor: "#000000"
    property real highlightOpacity: 0.5
    property bool showNumbers: true

    flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
    color: "transparent"

    Repeater {
        model: root.zones
        delegate: Rectangle {
            required property var modelData
            readonly property bool highlighted: root.highlightedIndices.indexOf(modelData.index) !== -1
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            radius: 2
            // Same look as the editor's preview. At the default opacity (35%) unselected
            // zones are 30% opaque and the zones under the cursor 75%.
            color: highlighted
                ? Qt.rgba(root.highlightColor.r, root.highlightColor.g, root.highlightColor.b, Math.min(0.9, root.highlightOpacity * 2.15))
                : Qt.rgba(root.zoneColor.r, root.zoneColor.g, root.zoneColor.b, root.highlightOpacity * 0.86)
            border.color: Qt.rgba(root.borderColor.r, root.borderColor.g, root.borderColor.b, highlighted ? 0.7 : 0.4)
            border.width: 1

            Column {
                anchors.centerIn: parent
                visible: root.showNumbers
                spacing: 2

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: modelData.index + 1
                    color: root.numberColor
                    font.pixelSize: Math.max(12, Math.min(modelData.width, modelData.height) / 6)
                    font.bold: true
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: modelData.width > 140 && modelData.height > 100
                    text: Math.round(modelData.width) + " × " + Math.round(modelData.height)
                    color: root.numberColor
                    opacity: 0.85
                    font.pixelSize: Math.max(12, Math.min(18, modelData.width / 14))
                }
            }
        }
    }

    // Outline of the exact area the window will fill, e.g. when spanning zones.
    Rectangle {
        visible: root.target !== null
        x: root.target ? root.target.x : 0
        y: root.target ? root.target.y : 0
        width: root.target ? root.target.width : 0
        height: root.target ? root.target.height : 0
        radius: 2
        color: "transparent"
        border.color: root.highlightColor
        border.width: 2
    }

    Rectangle {
        visible: root.label.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.08
        width: labelText.implicitWidth + 32
        height: labelText.implicitHeight + 20
        radius: 3
        color: "#262626"

        Text {
            id: labelText
            anchors.centerIn: parent
            text: root.label
            color: "#FFFFFF"
            font.pixelSize: 32
        }
    }
}
