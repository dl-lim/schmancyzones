// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "config.h"
#include "overlay.h"
#include "zoneengine.h"

#include "plugin.h"
#include "window.h"

#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>

#include <memory>

namespace KWin
{
class Window;
class LogicalOutput;
class VirtualDesktop;
}

class DragFilter;
class DBusInterface;

/// Where a window sits: a layout on an output, and the zones it covers.
struct ZoneTarget {
    QString output; // connector name, or "*" when zones span all monitors
    QString desktop; // virtual desktop id the layout was looked up for
    QString layout;
    SZ::ZoneSet zones;

    bool isValid() const
    {
        return !output.isEmpty() && !zones.isEmpty();
    }
    bool operator==(const ZoneTarget &other) const = default;
};

class SchmancyZones : public KWin::Plugin
{
    Q_OBJECT

public:
    SchmancyZones();
    ~SchmancyZones() override;

    const SZ::Config &config() const
    {
        return m_config;
    }

    // Called by the input filter during a drag.
    bool isManagedDrag(KWin::Window *window) const
    {
        return window && m_drag.window == window;
    }
    void dragUpdate(const QPointF &position, Qt::KeyboardModifiers modifiers);
    void dragToggleZones();
    void dragToggleSelectMany();
    void dragCancelled();

    // Operations shared by shortcuts and D-Bus.
    void reloadConfig();
    QJsonArray outputsInfo() const;
    QJsonArray windowsInfo() const;
    QJsonObject dragInfo() const;
    bool moveWindowToZones(const QString &windowId, const SZ::ZoneSet &zones);
    bool setLayout(const QString &output, const QString &desktop, const QString &layoutId);
    void moveActiveWindow(SZ::Direction direction, bool extend);
    void switchActiveOutputLayout(int quickKey);
    void cycleZoneWindows(bool forward);
    void flashZones();
    void launchEditor();

private:
    struct WindowState {
        ZoneTarget target;
        QRectF restoreGeometry; // size before the window first went into a zone
        bool hasRestoreGeometry = false;
    };

    struct DragState {
        QPointer<KWin::Window> window;
        bool active = false; // zones shown
        bool toggled = false; // right click inverted the Shift behaviour
        bool selectManyToggled = false; // middle click
        bool cancelled = false;
        bool electricOverridden = false;
        bool savedElectricMaximize = false;
        bool savedElectricTiling = false;
        bool opacityOverridden = false;
        qreal savedOpacity = 1.0;
        QRectF startGeometry;
        ZoneTarget previousTarget; // restored if the drag is cancelled
        QString output; // output key of the current zone set
        QString desktop;
        QString layout;
        QList<QRectF> rects;
        SZ::HighlightState highlight;
        QPointF lastPosition;
    };

    void setupShortcuts();
    void watchConfig();
    /// Reload the plugin when a different build is installed (after `yay -U`).
    void watchForUpdates();
    /// Turn KWin's edge snapping off (setting on) or give it back (setting off / unloading).
    void applyEdgeSnapping();
    void restoreEdgeSnapping();
    void setKwinEdgeOptions(bool maximize, bool tiling);
    void loadState();
    void saveState() const;
    void saveConfig();

    void handleWindowAdded(KWin::Window *window);
    void handleMoveStarted(KWin::Window *window);
    void handleMoveFinished(KWin::Window *window);
    void handleWindowClosed(KWin::Window *window);
    void handleWorkAreaChanged();

    bool isEligible(KWin::Window *window) const;
    void setDragActive(bool active);
    void endDrag();
    void updateOverlay();
    /// Settings with zone colours resolved (Plasma accent colour when enabled).
    SZ::Settings appearance() const;

    QString outputKey(KWin::LogicalOutput *output) const;
    KWin::LogicalOutput *outputForKey(const QString &key) const;
    QString desktopId(KWin::LogicalOutput *output) const;
    QRectF workArea(const QString &outputKey) const;
    const SZ::Layout *layoutFor(const QString &outputKey, const QString &desktop) const;
    QList<QRectF> zoneRects(const QString &outputKey, const QString &desktop) const;
    QList<OverlayScreen> overlayScreens(bool includeAll) const;

    /// Moves a window into zones. Returns false if the target is not on an existing output/layout.
    bool place(KWin::Window *window, const ZoneTarget &target);
    /// Re-place every zoned window, e.g. after a layout or work area change.
    void reflowWindows(bool layoutChanged);
    KWin::Window *windowById(const QString &id) const;

    SZ::Config m_config;
    QString m_configPath;
    QString m_statePath;
    QFileSystemWatcher m_watcher;
    QFileSystemWatcher m_updateWatcher;
    QTimer m_updateTimer;
    bool m_reloadRequested = false;

    // KWin's own drag-to-edge maximise/tile, turned off while the plugin runs (a setting).
    bool m_edgeOverride = false;
    bool m_savedEdgeMaximize = true;
    bool m_savedEdgeTiling = true;
    bool m_changingEdgeOptions = false;
    QTimer m_reloadTimer;
    QByteArray m_lastWrittenConfig;

    std::unique_ptr<DragFilter> m_filter;
    std::unique_ptr<Overlay> m_overlay;
    std::unique_ptr<DBusInterface> m_dbus;

    QHash<KWin::Window *, WindowState> m_windows;
    QHash<QString, ZoneTarget> m_lastZoneByClass; // "reopen in last zone"
    DragState m_drag;
};
