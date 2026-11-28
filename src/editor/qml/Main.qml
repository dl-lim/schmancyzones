// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window

    width: 1280
    height: 820
    minimumWidth: 960
    minimumHeight: 640
    visible: true
    title: "SchmancyZones" + (backend.dirty ? " — unsaved changes" : "")

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8

            TabBar {
                id: tabs
                currentIndex: startPage === "settings" ? 1 : 0
                TabButton { text: "Layouts"; width: implicitWidth + 24 }
                TabButton { text: "Settings"; width: implicitWidth + 24 }
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideLeft
                opacity: 0.7
                text: backend.pluginRunning ? "Connected to KWin" : "KWin plugin not running: changes apply when it loads"
            }

            Button {
                text: "Revert"
                enabled: backend.dirty
                onClicked: backend.revert()
            }
            Button {
                text: "Save"
                highlighted: true
                enabled: backend.dirty
                onClicked: backend.save()
            }
        }
    }

    footer: Label {
        visible: backend.lastError.length > 0
        text: backend.lastError
        color: "#c0392b"
        padding: 8
        wrapMode: Text.Wrap
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabs.currentIndex

        LayoutsPage {}
        SettingsPage {}
    }

    Shortcut {
        sequences: [StandardKey.Save]
        onActivated: backend.save()
    }

    onClosing: (close) => {
        if (backend.dirty) {
            close.accepted = false
            unsavedDialog.open()
        }
    }

    Dialog {
        id: unsavedDialog
        anchors.centerIn: parent
        modal: true
        title: "Save changes?"
        standardButtons: Dialog.Save | Dialog.Discard | Dialog.Cancel
        Label { text: "Your layout changes have not been saved." }
        onAccepted: { if (backend.save()) Qt.quit() }
        onDiscarded: { backend.revert(); Qt.quit() }
    }
}
