// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "layout.h"
#include "zoneengine.h"

#include <QColor>
#include <QMap>
#include <QStringList>

namespace SZ
{

/// User settings. Defaults follow FancyZones unless noted.
struct Settings {
    // Dragging
    bool shiftDrag = true; // true: hold Shift to show zones. false: zones always shown, Shift bypasses.
    bool mouseSwitch = false; // right click while dragging toggles zones on/off
    bool middleClickSpan = true; // middle click while dragging toggles multi-zone selection (FancyZones default: off)
    bool makeDraggedWindowTransparent = true;
    bool restoreSize = true; // restore the pre-zone size when dragging a window out of its zone (FancyZones default: off)
    bool showZonesOnAllMonitors = false;
    bool spanZonesAcrossMonitors = false; // one layout stretched across every monitor
    OverlapAlgorithm overlapAlgorithm = OverlapAlgorithm::Smallest;

    // Window behaviour
    bool displayChangeMoveWindows = true; // keep windows in their zones when the work area changes
    bool layoutChangeMoveWindows = false; // move windows into the same zone index when the layout changes
    bool appLastZoneMoveWindows = false; // reopen apps in the zone they were last in
    bool allowChildWindows = false; // snap transient/dialog windows too
    bool disableKwinEdgeSnapping = true; // turn off KWin's drag-to-edge maximise/tile while running
    QStringList excludedApps; // window classes, case-insensitive substring match

    // Keyboard
    bool moveWindowsBasedOnPosition = true; // arrows move by position; false = by zone index (FancyZones default: index)
    bool moveWindowAcrossMonitors = false;
    bool quickLayoutSwitch = true;
    bool flashZonesOnQuickSwitch = true;
    bool windowSwitching = true; // cycle windows that share a zone

    // Appearance (default palette: EndeavourOS purple)
    QColor zoneColor = QColor(QStringLiteral("#9B6FD4"));
    QColor zoneBorderColor = QColor(QStringLiteral("#E2D4F7")); // purplish white, drawn at low opacity
    QColor zoneHighlightColor = QColor(QStringLiteral("#7F3FBF"));
    QColor zoneNumberColor = QColor(QStringLiteral("#FFFFFF"));
    int zoneHighlightOpacity = 35; // percent; unselected zones use half of this
    bool useAccentColour = false; // take zone colours from the Plasma colour scheme instead
    bool showZoneNumber = true;
    bool layoutNameLabel = true;
    int layoutNameLabelDuration = 1500; // ms

    bool isExcluded(const QString &windowClass) const;
    /// These settings with the zone colours derived from @p accent when useAccentColour is on.
    Settings withAccent(const QColor &accent) const;

    QJsonObject toJson() const;
    static Settings fromJson(const QJsonObject &object);
    bool operator==(const Settings &other) const = default;
};

/// Which layout is active on a monitor (output connector name) and virtual desktop.
struct Assignment {
    QString output; // e.g. "DP-2"; "*" for the combined area when spanning monitors
    QString desktop; // virtual desktop id; empty = every desktop without its own assignment
    QString layout; // layout id

    bool operator==(const Assignment &other) const = default;
};

struct Config {
    // 2: new default palette; version 1 files still holding the old default colours are migrated.
    // 4: Horizontal/Vertical default layouts by monitor orientation; added to older files.
    // 5: purplish-white border default; files still holding version 4's dark purple are migrated.
    static constexpr int s_version = 5;

    Settings settings;
    QList<Layout> layouts;
    QList<Assignment> assignments;
    QMap<int, QString> quickKeys; // 0..9 -> layout id, for Ctrl+Meta+Alt+<digit>
    QString defaultLayout; // landscape monitors with nothing assigned
    QString defaultPortraitLayout; // portrait monitors (taller than wide) with nothing assigned

    static Config defaults();

    const Layout *layout(const QString &id) const;
    /// The layout in effect for an output and desktop. Without an assignment, the landscape or
    /// portrait default applies depending on @p portrait.
    const Layout *layoutFor(const QString &output, const QString &desktop, bool portrait = false) const;
    /// Assign a layout. With an empty @p desktop the assignment applies to all desktops of the output.
    void assign(const QString &output, const QString &desktop, const QString &layoutId);

    QJsonObject toJson() const;
    static Config fromJson(const QJsonObject &object, QStringList *warnings = nullptr);

    static QString defaultPath(); // $XDG_CONFIG_HOME/schmancyzones/config.json
    static Config load(const QString &path, QStringList *warnings = nullptr);
    bool save(const QString &path, QString *error = nullptr) const;
};

QString overlapAlgorithmToString(OverlapAlgorithm algorithm);
OverlapAlgorithm overlapAlgorithmFromString(const QString &value);

} // namespace SZ
