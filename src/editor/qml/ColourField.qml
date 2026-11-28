// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

RowLayout {
    id: field

    property string label
    property string key
    readonly property string value: backend.settings[key] || "#000000"

    Label {
        text: field.label
        Layout.preferredWidth: 200
    }
    Rectangle {
        width: 28
        height: 28
        radius: 4
        color: field.value
        border.color: "#808080"
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: dialog.open()
        }
    }
    TextField {
        Layout.preferredWidth: 110
        text: field.value
        validator: RegularExpressionValidator { regularExpression: /#[0-9A-Fa-f]{6}/ }
        onEditingFinished: backend.setSetting(field.key, text)
    }
    ColorDialog {
        id: dialog
        selectedColor: field.value
        onAccepted: backend.setSetting(field.key, selectedColor.toString())
    }
}
