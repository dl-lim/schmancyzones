// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    contentWidth: availableWidth

    readonly property var s: backend.settings

    component Toggle: CheckBox {
        property string key
        property string help
        checked: !!page.s[key]
        onToggled: backend.setSetting(key, checked)
        ToolTip.visible: help.length > 0 && hovered
        ToolTip.text: help
        ToolTip.delay: 500
    }

    ColumnLayout {
        width: page.availableWidth - 24
        x: 12
        spacing: 12

        Item { height: 4 }

        GroupBox {
            title: "Dragging windows"
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                Toggle { key: "shiftDrag"; text: "Hold Shift to show zones while dragging"; help: "When off, zones show on every drag and holding Shift lets the window move freely." }
                Toggle { key: "disableKwinEdgeSnapping"; text: "Turn off KDE's own snapping to screen edges while SchmancyZones runs"; help: "KDE maximises a window dragged to the top edge and half-tiles one dragged to a side edge. Turning SchmancyZones off or uninstalling it brings that back; KDE's settings files are never changed." }
                Toggle { key: "mouseSwitch"; text: "Right-click while dragging turns zones on or off" }
                Toggle { key: "middleClickSpan"; text: "Middle-click while dragging selects several zones (like holding Ctrl)" }
                Toggle { key: "makeDraggedWindowTransparent"; text: "Make the dragged window transparent" }
                Toggle { key: "restoreSize"; text: "Restore a window's original size when it is dragged out of a zone" }
                Toggle { key: "showZonesOnAllMonitors"; text: "Show zones on all monitors while dragging" }
                Toggle { key: "spanZonesAcrossMonitors"; text: "Treat all monitors as one area for zones" }
                RowLayout {
                    Label { text: "When zones overlap, choose the" }
                    ComboBox {
                        id: overlap
                        readonly property var values: ["smallest", "largest", "positional", "closestCentre"]
                        model: ["smallest zone", "largest zone", "zone by position", "zone with the closest centre"]
                        currentIndex: Math.max(0, values.indexOf(page.s.overlapAlgorithm))
                        onActivated: (index) => backend.setSetting("overlapAlgorithm", values[index])
                    }
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    opacity: 0.75
                    text: "Hold Ctrl while dragging to select a range of zones. Dropping on the boundary between two zones spans both; the distance that counts as \"on the boundary\" is set per layout (Span distance)."
                }
            }
        }

        GroupBox {
            title: "Window behaviour"
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                Toggle { key: "displayChangeMoveWindows"; text: "Keep windows in their zones when monitors or panels change" }
                Toggle { key: "layoutChangeMoveWindows"; text: "Move windows to the same zone numbers when the layout changes" }
                Toggle { key: "appLastZoneMoveWindows"; text: "Open applications in the zone they were last in" }
                Toggle { key: "allowChildWindows"; text: "Allow dialogs and other child windows to snap" }
                Label { text: "Exclude applications (window class, one per line):" }
                TextArea {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 90
                    text: (page.s.excludedApps || []).join("\n")
                    placeholderText: "e.g. steam"
                    onEditingFinished: backend.setSetting("excludedApps", text)
                }
            }
        }

        GroupBox {
            title: "Keyboard"
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                Toggle { key: "moveWindowsBasedOnPosition"; text: "Arrow shortcuts move windows by position (off: cycle through zone numbers)" }
                Toggle { key: "moveWindowAcrossMonitors"; text: "Arrow shortcuts continue onto the next monitor" }
                Toggle { key: "quickLayoutSwitch"; text: "Switch layouts with Ctrl+Meta+Alt+number" }
                Toggle { key: "flashZonesOnQuickSwitch"; text: "Flash the zones after switching layouts" }
                Toggle { key: "windowSwitching"; text: "Cycle through windows that share a zone" }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    opacity: 0.75
                    text: "Default shortcuts: Ctrl+Meta+Alt+Arrow moves the active window to the next zone, adding Shift extends it across zones, Ctrl+Meta+Alt+0–9 switches layouts, Ctrl+Meta+Alt+PgUp/PgDn cycles windows in a zone and Meta+Shift+E opens this editor. Change them in System Settings › Keyboard › Shortcuts › KWin (search \"SchmancyZones\")."
                }
            }
        }

        GroupBox {
            title: "Appearance"
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                Toggle { key: "useAccentColour"; text: "Use the Plasma accent colour for zones"; help: "Zone, highlight and border colours follow your colour scheme instead of the colours below." }
                ColumnLayout {
                    enabled: !page.s.useAccentColour
                    opacity: enabled ? 1 : 0.5
                    ColourField { label: "Zone colour"; key: "zoneColor" }
                    ColourField { label: "Highlight colour"; key: "zoneHighlightColor" }
                    ColourField { label: "Border colour"; key: "zoneBorderColor" }
                }
                ColourField { label: "Number colour"; key: "zoneNumberColor" }
                RowLayout {
                    Label { text: "Zone opacity"; Layout.preferredWidth: 200 }
                    Slider {
                        from: 0; to: 100; stepSize: 5
                        value: page.s.zoneHighlightOpacity || 0
                        onMoved: backend.setSetting("zoneHighlightOpacity", Math.round(value))
                    }
                    Label { text: Math.round(page.s.zoneHighlightOpacity || 0) + "%" }
                }
                Toggle { key: "showZoneNumber"; text: "Show zone numbers" }
                Toggle { key: "layoutNameLabel"; text: "Show the layout name when switching layouts" }
            }
        }

        Label {
            opacity: 0.6
            text: "Configuration file: " + backend.configPath
        }
        Item { height: 8 }
    }
}
