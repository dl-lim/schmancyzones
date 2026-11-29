// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "schmancyzones.h"

#include "dbusinterface.h"
#include "dragfilter.h"

#include "core/output.h"
#include "input.h"
#include "options.h"
#include "outline.h"
#include "virtualdesktops.h"
#include "window.h"
#include "workspace.h"

#include <KConfigGroup>
#include <KGlobalAccel>
#include <KSharedConfig>

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDBusConnection>
#include <QDBusMessage>

#include <dlfcn.h>

Q_LOGGING_CATEGORY(SZ_LOG, "schmancyzones", QtInfoMsg)

using namespace KWin;

namespace
{
const QString s_spanKey = QStringLiteral("*");

QJsonObject rectToJson(const QRectF &rect)
{
    return QJsonObject{
        {QStringLiteral("x"), rect.x()},
        {QStringLiteral("y"), rect.y()},
        {QStringLiteral("width"), rect.width()},
        {QStringLiteral("height"), rect.height()},
    };
}

QJsonArray zonesToJson(const SZ::ZoneSet &zones)
{
    QJsonArray array;
    for (int zone : zones) {
        array.append(zone);
    }
    return array;
}

QJsonObject targetToJson(const ZoneTarget &target)
{
    return QJsonObject{
        {QStringLiteral("output"), target.output},
        {QStringLiteral("desktop"), target.desktop},
        {QStringLiteral("layout"), target.layout},
        {QStringLiteral("zones"), zonesToJson(target.zones)},
    };
}

ZoneTarget targetFromJson(const QJsonObject &object)
{
    ZoneTarget target;
    target.output = object.value(QStringLiteral("output")).toString();
    target.desktop = object.value(QStringLiteral("desktop")).toString();
    target.layout = object.value(QStringLiteral("layout")).toString();
    for (const QJsonValue &zone : object.value(QStringLiteral("zones")).toArray()) {
        target.zones.append(zone.toInt());
    }
    return target;
}
}

SchmancyZones::SchmancyZones()
    : m_configPath(qEnvironmentVariable("SCHMANCYZONES_CONFIG", SZ::Config::defaultPath()))
    , m_statePath(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/schmancyzones/state.json"))
    , m_filter(std::make_unique<DragFilter>(this))
    , m_overlay(std::make_unique<Overlay>())
{
    QStringList warnings;
    m_config = SZ::Config::load(m_configPath, &warnings);
    for (const QString &warning : std::as_const(warnings)) {
        qCWarning(SZ_LOG) << warning;
    }
    if (!QFile::exists(m_configPath)) {
        saveConfig(); // give the editor and the user a file to start from
    }
    loadState();

    input()->installInputEventFilter(m_filter.get());

    const auto windows = workspace()->windows();
    for (Window *window : windows) {
        handleWindowAdded(window);
    }
    connect(workspace(), &Workspace::windowAdded, this, [this](Window *window) {
        handleWindowAdded(window);
        if (m_config.settings.appLastZoneMoveWindows) {
            QTimer::singleShot(0, this, [this, window = QPointer<Window>(window)] {
                if (!window || !isEligible(window)) {
                    return;
                }
                const auto it = m_lastZoneByClass.constFind(window->resourceClass());
                if (it != m_lastZoneByClass.constEnd()) {
                    WindowState &state = m_windows[window];
                    state.restoreGeometry = window->frameGeometry();
                    state.hasRestoreGeometry = true;
                    place(window, *it);
                }
            });
        }
    });

    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(150);
    connect(&m_reloadTimer, &QTimer::timeout, this, [this] {
        QFile file(m_configPath);
        if (file.open(QIODevice::ReadOnly) && file.readAll() == m_lastWrittenConfig) {
            return; // our own write
        }
        reloadConfig();
    });
    watchConfig();
    watchForUpdates();

    // KWin re-reads its options from kwinrc on reconfigure; keep edge snapping off afterwards,
    // remembering the new values as what to give back later.
    // Each option is handled on its own: KWin updates them one at a time.
    connect(options, &Options::electricBorderMaximizeChanged, this, [this] {
        if (m_changingEdgeOptions || !m_edgeOverride || !options->electricBorderMaximize()) {
            return;
        }
        m_savedEdgeMaximize = true;
        setKwinEdgeOptions(false, options->electricBorderTiling());
    });
    connect(options, &Options::electricBorderTilingChanged, this, [this] {
        if (m_changingEdgeOptions || !m_edgeOverride || !options->electricBorderTiling()) {
            return;
        }
        m_savedEdgeTiling = true;
        setKwinEdgeOptions(options->electricBorderMaximize(), false);
    });
    applyEdgeSnapping();

    auto *workAreaTimer = new QTimer(this);
    workAreaTimer->setSingleShot(true);
    workAreaTimer->setInterval(100);
    connect(workAreaTimer, &QTimer::timeout, this, &SchmancyZones::handleWorkAreaChanged);
    connect(workspace(), &Workspace::geometryChanged, workAreaTimer, qOverload<>(&QTimer::start));
    connect(workspace(), &Workspace::outputsChanged, workAreaTimer, qOverload<>(&QTimer::start));

    setupShortcuts();
    m_dbus = std::make_unique<DBusInterface>(this);
    qCInfo(SZ_LOG) << "build" << SCHMANCYZONES_BUILD_ID << "loaded with" << m_config.layouts.size() << "layouts from" << m_configPath;
}

SchmancyZones::~SchmancyZones()
{
    endDrag();
    restoreEdgeSnapping(); // unloading gives KWin its own snapping back
    if (input()) {
        input()->uninstallInputEventFilter(m_filter.get());
    }
}

// ---------------------------------------------------------------------------
// Configuration and state

void SchmancyZones::watchConfig()
{
    // QSaveFile and editors replace the file atomically, so watch the directory as well as the file.
    const QString directory = QFileInfo(m_configPath).absolutePath();
    QDir().mkpath(directory);
    m_watcher.addPath(directory);
    if (QFile::exists(m_configPath)) {
        m_watcher.addPath(m_configPath);
    }
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        if (QFile::exists(m_configPath) && !m_watcher.files().contains(m_configPath)) {
            m_watcher.addPath(m_configPath);
        }
        m_reloadTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        m_reloadTimer.start();
    });
}

namespace
{
QString ownLibraryPath()
{
    Dl_info info;
    if (dladdr(reinterpret_cast<void *>(&ownLibraryPath), &info) && info.dli_fname) {
        return QFileInfo(QFile::decodeName(info.dli_fname)).absoluteFilePath();
    }
    return {};
}

void callKWinPlugins(const QString &method)
{
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Plugins"), QStringLiteral("org.kde.KWin.Plugins"), method);
    message << QStringLiteral("schmancyzones");
    // Asynchronous: KWin handles it from its event loop, after this plugin has returned.
    QDBusConnection::sessionBus().send(message);
}
}

void SchmancyZones::watchForUpdates()
{
    // Installed through the loader as <dir>/schmancyzones-impl-<id>.so, with <dir>/current
    // naming the build that should run. When an upgrade points "current" at a different build,
    // ask KWin to unload and load the plugin, which brings in the new build.
    const QFileInfo self(ownLibraryPath());
    if (!self.fileName().startsWith(QLatin1String("schmancyzones-impl-"))) {
        return;
    }
    const QString directory = self.absolutePath();
    const QString currentPath = directory + QStringLiteral("/current");
    m_updateWatcher.addPath(directory);
    if (QFile::exists(currentPath)) {
        m_updateWatcher.addPath(currentPath);
    }
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(1500); // let the package manager finish writing files

    auto schedule = [this, currentPath] {
        if (QFile::exists(currentPath) && !m_updateWatcher.files().contains(currentPath)) {
            m_updateWatcher.addPath(currentPath);
        }
        m_updateTimer.start();
    };
    connect(&m_updateWatcher, &QFileSystemWatcher::directoryChanged, this, schedule);
    connect(&m_updateWatcher, &QFileSystemWatcher::fileChanged, this, schedule);

    connect(&m_updateTimer, &QTimer::timeout, this, [this, directory, currentPath, ownName = self.fileName()] {
        if (m_reloadRequested) {
            return;
        }
        QFile current(currentPath);
        if (!current.open(QIODevice::ReadOnly)) {
            return;
        }
        const QString installed = QString::fromUtf8(current.readAll()).trimmed();
        if (installed.isEmpty() || installed == ownName || !QFile::exists(directory + QLatin1Char('/') + installed)) {
            return;
        }
        if (m_drag.window) {
            m_updateTimer.start(); // never swap code in the middle of a drag
            return;
        }
        m_reloadRequested = true;
        qCInfo(SZ_LOG) << "new build installed:" << installed << "- reloading";
        callKWinPlugins(QStringLiteral("UnloadPlugin"));
        callKWinPlugins(QStringLiteral("LoadPlugin"));
    });
}

void SchmancyZones::setKwinEdgeOptions(bool maximize, bool tiling)
{
    m_changingEdgeOptions = true;
    options->setElectricBorderMaximize(maximize);
    options->setElectricBorderTiling(tiling);
    m_changingEdgeOptions = false;
}

void SchmancyZones::applyEdgeSnapping()
{
    // Runtime only: kwinrc is never written, so nothing needs undoing on disk.
    if (m_config.settings.disableKwinEdgeSnapping) {
        if (!m_edgeOverride) {
            m_savedEdgeMaximize = options->electricBorderMaximize();
            m_savedEdgeTiling = options->electricBorderTiling();
            m_edgeOverride = true;
        }
        setKwinEdgeOptions(false, false);
    } else {
        restoreEdgeSnapping();
    }
}

void SchmancyZones::restoreEdgeSnapping()
{
    if (!m_edgeOverride) {
        return;
    }
    m_edgeOverride = false;
    setKwinEdgeOptions(m_savedEdgeMaximize, m_savedEdgeTiling);
}

void SchmancyZones::reloadConfig()
{
    QStringList warnings;
    m_config = SZ::Config::load(m_configPath, &warnings);
    for (const QString &warning : std::as_const(warnings)) {
        qCWarning(SZ_LOG) << warning;
    }
    {
        QFile file(m_configPath);
        if (file.open(QIODevice::ReadOnly)) {
            m_lastWrittenConfig = file.readAll();
        }
    }
    qCInfo(SZ_LOG) << "configuration reloaded," << m_config.layouts.size() << "layouts";
    applyEdgeSnapping();
    reflowWindows(false);
    if (m_drag.window && m_drag.active) {
        m_drag.output.clear(); // recompute zones on the next pointer motion
    }
}

void SchmancyZones::saveConfig()
{
    QString error;
    if (!m_config.save(m_configPath, &error)) {
        qCWarning(SZ_LOG) << "cannot save" << m_configPath << error;
        return;
    }
    QFile file(m_configPath);
    if (file.open(QIODevice::ReadOnly)) {
        m_lastWrittenConfig = file.readAll();
    }
}

void SchmancyZones::loadState()
{
    QFile file(m_statePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject classes = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("lastZoneByClass")).toObject();
    for (auto it = classes.begin(); it != classes.end(); ++it) {
        const ZoneTarget target = targetFromJson(it.value().toObject());
        if (target.isValid()) {
            m_lastZoneByClass.insert(it.key(), target);
        }
    }
}

void SchmancyZones::saveState() const
{
    QJsonObject classes;
    for (auto it = m_lastZoneByClass.cbegin(); it != m_lastZoneByClass.cend(); ++it) {
        classes.insert(it.key(), targetToJson(it.value()));
    }
    QDir().mkpath(QFileInfo(m_statePath).absolutePath());
    QSaveFile file(m_statePath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("lastZoneByClass"), classes}}).toJson());
        file.commit();
    }
}

// ---------------------------------------------------------------------------
// Geometry helpers

QString SchmancyZones::outputKey(LogicalOutput *output) const
{
    if (m_config.settings.spanZonesAcrossMonitors) {
        return s_spanKey;
    }
    return output ? output->name() : QString();
}

LogicalOutput *SchmancyZones::outputForKey(const QString &key) const
{
    const auto outputs = workspace()->outputs();
    if (key == s_spanKey) {
        return workspace()->activeOutput();
    }
    for (LogicalOutput *output : outputs) {
        if (output->name() == key) {
            return output;
        }
    }
    return nullptr;
}

QString SchmancyZones::desktopId(LogicalOutput *output) const
{
    VirtualDesktop *desktop = VirtualDesktopManager::self()->currentDesktop(output);
    return desktop ? desktop->id() : QString();
}

QRectF SchmancyZones::workArea(const QString &outputKey) const
{
    if (outputKey == s_spanKey) {
        QRectF area;
        const auto outputs = workspace()->outputs();
        for (LogicalOutput *output : outputs) {
            const QRectF outputArea = workspace()->clientArea(MaximizeArea, output);
            area = area.isNull() ? outputArea : area.united(outputArea);
        }
        return area;
    }
    LogicalOutput *output = outputForKey(outputKey);
    return output ? QRectF(workspace()->clientArea(MaximizeArea, output)) : QRectF();
}

const SZ::Layout *SchmancyZones::layoutFor(const QString &outputKey, const QString &desktop) const
{
    // Monitors taller than wide use the portrait default when nothing is assigned.
    const QRectF area = workArea(outputKey);
    return m_config.layoutFor(outputKey, desktop, area.height() > area.width());
}

QList<QRectF> SchmancyZones::zoneRects(const QString &outputKey, const QString &desktop) const
{
    const SZ::Layout *layout = layoutFor(outputKey, desktop);
    const QRectF area = workArea(outputKey);
    if (!layout || area.isEmpty()) {
        return {};
    }
    return layout->zoneRects(area);
}

QList<OverlayScreen> SchmancyZones::overlayScreens(bool includeAll) const
{
    QList<OverlayScreen> screens;
    if (m_config.settings.spanZonesAcrossMonitors) {
        OverlayScreen screen;
        const auto outputs = workspace()->outputs();
        for (LogicalOutput *output : outputs) {
            const QRectF geometry = output->geometryF();
            screen.geometry = screen.geometry.isNull() ? geometry : screen.geometry.united(geometry);
        }
        const QString desktop = desktopId(workspace()->activeOutput());
        screen.zones = zoneRects(s_spanKey, desktop);
        if (const SZ::Layout *layout = layoutFor(s_spanKey, desktop)) {
            screen.label = layout->name;
        }
        if (m_drag.window && m_drag.active) {
            screen.highlighted = m_drag.highlight.zones();
            screen.target = SZ::combinedRect(m_drag.rects, screen.highlighted);
        }
        screens.append(screen);
        return screens;
    }

    const auto outputs = workspace()->outputs();
    for (LogicalOutput *output : outputs) {
        const bool isDragOutput = m_drag.window && m_drag.active && output->name() == m_drag.output;
        if (!includeAll && !isDragOutput) {
            continue;
        }
        OverlayScreen screen;
        screen.geometry = output->geometryF();
        const QString desktop = desktopId(output);
        screen.zones = zoneRects(output->name(), desktop);
        if (const SZ::Layout *layout = layoutFor(output->name(), desktop)) {
            screen.label = layout->name;
        }
        if (isDragOutput) {
            screen.zones = m_drag.rects;
            screen.highlighted = m_drag.highlight.zones();
            screen.target = SZ::combinedRect(m_drag.rects, screen.highlighted);
        }
        screens.append(screen);
    }
    return screens;
}

bool SchmancyZones::isEligible(Window *window) const
{
    if (!window || window->isDeleted() || window->isInternal()) {
        return false;
    }
    const bool normal = window->isNormalWindow();
    const bool child = m_config.settings.allowChildWindows && window->isTransient() && !window->isSpecialWindow();
    if (!normal && !child) {
        return false;
    }
    if (!window->isMovable() || !window->isResizable() || window->isFullScreen()) {
        return false;
    }
    return !m_config.settings.isExcluded(window->resourceClass());
}

Window *SchmancyZones::windowById(const QString &id) const
{
    const auto windows = workspace()->windows();
    for (Window *window : windows) {
        if (window->internalId().toString(QUuid::WithoutBraces) == id || window->internalId().toString() == id) {
            return window;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Placement

bool SchmancyZones::place(Window *window, const ZoneTarget &target)
{
    if (!window || !target.isValid() || window->isFullScreen()) {
        return false;
    }
    const SZ::Layout *layout = layoutFor(target.output, target.desktop);
    if (!layout || layout->id != target.layout) {
        return false;
    }
    const QList<QRectF> rects = layout->zoneRects(workArea(target.output));
    for (int zone : target.zones) {
        if (zone < 0 || zone >= rects.size()) {
            return false;
        }
    }
    const QRectF rect = SZ::combinedRect(rects, target.zones);
    if (rect.isEmpty()) {
        return false;
    }

    if (window->maximizeMode() != MaximizeRestore) {
        window->maximize(MaximizeRestore);
    }
    if (window->quickTileMode() != QuickTileMode(QuickTileFlag::None)) {
        window->setQuickTileModeAtCurrentPosition(QuickTileFlag::None);
    }
    window->moveResize(rect);
    m_windows[window].target = target;
    return true;
}

void SchmancyZones::reflowWindows(bool fromDisplayChange)
{
    if (fromDisplayChange && !m_config.settings.displayChangeMoveWindows) {
        return;
    }
    const QList<Window *> windows = m_windows.keys(); // place() writes to m_windows
    for (Window *window : windows) {
        ZoneTarget target = m_windows.value(window).target;
        if (!target.isValid() || window == m_drag.window) {
            continue;
        }
        if (target.output != s_spanKey && !outputForKey(target.output)) {
            continue; // monitor unplugged; keep the zone for when it returns
        }
        const SZ::Layout *layout = layoutFor(target.output, target.desktop);
        if (!layout) {
            continue;
        }
        if (layout->id != target.layout) {
            if (!m_config.settings.layoutChangeMoveWindows) {
                m_windows[window].target = {};
                continue;
            }
            SZ::ZoneSet zones;
            for (int zone : std::as_const(target.zones)) {
                if (zone < layout->zoneCount()) {
                    zones.append(zone);
                }
            }
            if (zones.isEmpty()) {
                m_windows[window].target = {};
                continue;
            }
            target.layout = layout->id;
            target.zones = zones;
        }
        place(window, target);
    }
}

// ---------------------------------------------------------------------------
// Window tracking and dragging

void SchmancyZones::handleWindowAdded(Window *window)
{
    connect(window, &Window::interactiveMoveResizeStarted, this, [this, window] {
        handleMoveStarted(window);
    });
    connect(window, &Window::interactiveMoveResizeFinished, this, [this, window] {
        handleMoveFinished(window);
    });
    connect(window, &Window::closed, this, [this, window] {
        handleWindowClosed(window);
    });
}

void SchmancyZones::handleWindowClosed(Window *window)
{
    if (m_drag.window == window) {
        endDrag();
    }
    const WindowState state = m_windows.take(window);
    if (state.target.isValid() && !window->resourceClass().isEmpty()) {
        m_lastZoneByClass.insert(window->resourceClass(), state.target);
        saveState();
    }
}

void SchmancyZones::handleMoveStarted(Window *window)
{
    if (window->isInteractiveResize()) {
        // A hand-resized window no longer belongs to its zone.
        m_windows.remove(window);
        return;
    }
    if (!window->isInteractiveMove() || !isEligible(window)) {
        return;
    }

    m_drag = DragState{};
    m_drag.window = window;
    m_drag.startGeometry = window->frameGeometry();

    auto it = m_windows.find(window);
    if (it != m_windows.end() && it->target.isValid()) {
        m_drag.previousTarget = it->target;
        it->target = {};
        if (m_config.settings.restoreSize && it->hasRestoreGeometry) {
            // Shrink back to the pre-zone size, keeping the grab point under the cursor.
            const QRectF geometry = window->frameGeometry();
            const QSizeF size = it->restoreGeometry.size();
            const QPointF cursor = input()->globalPointer();
            const QPointF relative((cursor.x() - geometry.x()) / std::max(geometry.width(), 1.0),
                                   (cursor.y() - geometry.y()) / std::max(geometry.height(), 1.0));
            const QPointF topLeft(cursor.x() - relative.x() * size.width(), cursor.y() - relative.y() * size.height());
            window->moveResize(QRectF(topLeft, size));
        }
    }

    dragUpdate(input()->globalPointer(), input()->keyboardModifiers());
}

void SchmancyZones::dragUpdate(const QPointF &position, Qt::KeyboardModifiers modifiers)
{
    if (!m_drag.window) {
        return;
    }
    m_drag.lastPosition = position;

    const bool shift = modifiers.testFlag(Qt::ShiftModifier);
    bool wanted = m_config.settings.shiftDrag ? shift : !shift;
    if (m_drag.toggled) {
        wanted = !wanted;
    }
    if (wanted != m_drag.active) {
        setDragActive(wanted);
    }
    if (!m_drag.active) {
        return;
    }

    LogicalOutput *output = workspace()->outputAt(position);
    const QString key = outputKey(output);
    const QString desktop = desktopId(m_config.settings.spanZonesAcrossMonitors ? workspace()->activeOutput() : output);
    bool screenChanged = false;
    if (key != m_drag.output || desktop != m_drag.desktop) {
        m_drag.output = key;
        m_drag.desktop = desktop;
        const SZ::Layout *layout = layoutFor(key, desktop);
        m_drag.layout = layout ? layout->id : QString();
        m_drag.rects = zoneRects(key, desktop);
        m_drag.highlight.reset();
        screenChanged = true;
    }

    const SZ::Layout *layout = m_config.layout(m_drag.layout);
    const double radius = layout ? layout->sensitivityRadius : 20;
    const bool selectMany = modifiers.testFlag(Qt::ControlModifier) || m_drag.selectManyToggled;
    const bool changed = m_drag.highlight.update(m_drag.rects, position, radius, m_config.settings.overlapAlgorithm, selectMany);
    if (changed || screenChanged || !m_overlay->isVisible()) {
        updateOverlay();
    }
}

void SchmancyZones::dragToggleZones()
{
    m_drag.toggled = !m_drag.toggled;
    dragUpdate(input()->globalPointer(), input()->keyboardModifiers());
}

void SchmancyZones::dragToggleSelectMany()
{
    m_drag.selectManyToggled = !m_drag.selectManyToggled;
    dragUpdate(input()->globalPointer(), input()->keyboardModifiers());
}

void SchmancyZones::dragCancelled()
{
    m_drag.cancelled = true;
}

void SchmancyZones::setDragActive(bool active)
{
    Window *window = m_drag.window;
    m_drag.active = active;
    if (active) {
        if (!m_drag.electricOverridden) {
            // Keep KWin's screen-edge maximise/tile from firing while zones are in charge.
            m_drag.savedElectricMaximize = options->electricBorderMaximize();
            m_drag.savedElectricTiling = options->electricBorderTiling();
            options->setElectricBorderMaximize(false);
            options->setElectricBorderTiling(false);
            m_drag.electricOverridden = true;
        }
        workspace()->outline()->hide();
        if (window && m_config.settings.makeDraggedWindowTransparent && !m_drag.opacityOverridden) {
            m_drag.savedOpacity = window->opacity();
            window->setOpacity(std::min(m_drag.savedOpacity, 0.5));
            m_drag.opacityOverridden = true;
        }
        m_drag.output.clear();
    } else {
        if (m_drag.electricOverridden) {
            options->setElectricBorderMaximize(m_drag.savedElectricMaximize);
            options->setElectricBorderTiling(m_drag.savedElectricTiling);
            m_drag.electricOverridden = false;
        }
        if (window && m_drag.opacityOverridden) {
            window->setOpacity(m_drag.savedOpacity);
            m_drag.opacityOverridden = false;
        }
        m_drag.highlight.reset();
        m_overlay->hide();
    }
}

void SchmancyZones::endDrag()
{
    if (m_drag.window || m_drag.active) {
        setDragActive(false);
    }
    m_drag = DragState{};
}

void SchmancyZones::handleMoveFinished(Window *window)
{
    if (m_drag.window != window) {
        return;
    }
    const bool apply = m_drag.active && !m_drag.cancelled && !m_drag.highlight.zones().isEmpty() && !m_drag.layout.isEmpty();
    const ZoneTarget target{m_drag.output, m_drag.desktop, m_drag.layout, m_drag.highlight.zones()};
    const ZoneTarget previous = m_drag.previousTarget;
    const QRectF startGeometry = m_drag.startGeometry;
    const bool cancelled = m_drag.cancelled;
    endDrag();

    if (cancelled) {
        if (previous.isValid()) {
            m_windows[window].target = previous; // KWin put the window back where it was
        }
        return;
    }
    if (apply) {
        WindowState &state = m_windows[window];
        if (!state.hasRestoreGeometry) {
            state.restoreGeometry = startGeometry;
            state.hasRestoreGeometry = true;
        }
        place(window, target);
        qCDebug(SZ_LOG) << "placed" << window->resourceClass() << "in zones" << target.zones << "of" << target.layout << "on" << target.output;
    } else {
        m_windows.remove(window); // dropped freely: forget the zone and the restore size
    }
}

SZ::Settings SchmancyZones::appearance() const
{
    if (!m_config.settings.useAccentColour) {
        return m_config.settings;
    }
    // Plasma's accent colour, or the colour scheme's selection colour when no accent is set.
    KSharedConfig::Ptr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    globals->reparseConfiguration();
    auto parse = [](const QString &value) {
        const QStringList parts = value.split(QLatin1Char(','));
        if (parts.size() < 3) {
            return QColor(value.trimmed()); // also accepts #rrggbb
        }
        return QColor(parts[0].trimmed().toInt(), parts[1].trimmed().toInt(), parts[2].trimmed().toInt());
    };
    QColor accent = parse(globals->group(QStringLiteral("General")).readEntry("AccentColor", QString()));
    if (!accent.isValid()) {
        accent = parse(globals->group(QStringLiteral("Colors:Selection")).readEntry("BackgroundNormal", QString()));
    }
    return m_config.settings.withAccent(accent);
}

void SchmancyZones::updateOverlay()
{
    if (!m_drag.window || !m_drag.active) {
        m_overlay->hide();
        return;
    }
    QList<OverlayScreen> screens = overlayScreens(m_config.settings.showZonesOnAllMonitors);
    for (OverlayScreen &screen : screens) {
        screen.label.clear(); // the layout name is only shown when switching layouts
    }
    m_overlay->show(screens, appearance());
}

void SchmancyZones::handleWorkAreaChanged()
{
    reflowWindows(true);
}

// ---------------------------------------------------------------------------
// Keyboard and D-Bus operations

void SchmancyZones::setupShortcuts()
{
    auto add = [this](const QString &id, const QString &text, const QKeySequence &key, auto &&slot) {
        auto *action = new QAction(this);
        action->setProperty("componentName", QStringLiteral("kwin"));
        action->setObjectName(id);
        action->setText(text);
        const QList<QKeySequence> keys = key.isEmpty() ? QList<QKeySequence>() : QList<QKeySequence>{key};
        KGlobalAccel::self()->setDefaultShortcut(action, keys);
        KGlobalAccel::self()->setShortcut(action, keys);
        connect(action, &QAction::triggered, this, slot);
    };

    const struct {
        SZ::Direction direction;
        const char *name;
        Qt::Key key;
    } directions[] = {
        {SZ::Direction::Left, "Left", Qt::Key_Left},
        {SZ::Direction::Right, "Right", Qt::Key_Right},
        {SZ::Direction::Up, "Up", Qt::Key_Up},
        {SZ::Direction::Down, "Down", Qt::Key_Down},
    };
    for (const auto &d : directions) {
        const SZ::Direction direction = d.direction;
        const QString name = QString::fromLatin1(d.name);
        add(QStringLiteral("SchmancyZones Move %1").arg(name),
            QStringLiteral("SchmancyZones: Move Window to Zone %1").arg(name),
            QKeySequence(Qt::META | Qt::CTRL | Qt::ALT | d.key),
            [this, direction] {
                moveActiveWindow(direction, false);
            });
        add(QStringLiteral("SchmancyZones Extend %1").arg(name),
            QStringLiteral("SchmancyZones: Extend Window to Zone %1").arg(name),
            QKeySequence(Qt::META | Qt::CTRL | Qt::ALT | Qt::SHIFT | d.key),
            [this, direction] {
                moveActiveWindow(direction, true);
            });
    }
    for (int digit = 0; digit <= 9; ++digit) {
        add(QStringLiteral("SchmancyZones Layout %1").arg(digit),
            QStringLiteral("SchmancyZones: Switch to Layout %1").arg(digit),
            QKeySequence(Qt::META | Qt::CTRL | Qt::ALT | Qt::Key(Qt::Key_0 + digit)),
            [this, digit] {
                switchActiveOutputLayout(digit);
            });
    }
    add(QStringLiteral("SchmancyZones Next Window In Zone"), QStringLiteral("SchmancyZones: Next Window in Zone"),
        QKeySequence(Qt::META | Qt::CTRL | Qt::ALT | Qt::Key_PageDown), [this] {
            cycleZoneWindows(true);
        });
    add(QStringLiteral("SchmancyZones Previous Window In Zone"), QStringLiteral("SchmancyZones: Previous Window in Zone"),
        QKeySequence(Qt::META | Qt::CTRL | Qt::ALT | Qt::Key_PageUp), [this] {
            cycleZoneWindows(false);
        });
    add(QStringLiteral("SchmancyZones Editor"), QStringLiteral("SchmancyZones: Open Layout Editor"),
        QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_E), [this] {
            launchEditor();
        });
    add(QStringLiteral("SchmancyZones Flash Zones"), QStringLiteral("SchmancyZones: Show Zones"),
        QKeySequence(), [this] {
            flashZones();
        });
}

bool SchmancyZones::moveWindowToZones(const QString &windowId, const SZ::ZoneSet &zones)
{
    Window *window = windowById(windowId);
    if (!isEligible(window) || zones.isEmpty()) {
        return false;
    }
    LogicalOutput *output = window->output();
    const QString key = outputKey(output);
    const QString desktop = desktopId(m_config.settings.spanZonesAcrossMonitors ? workspace()->activeOutput() : output);
    const SZ::Layout *layout = layoutFor(key, desktop);
    if (!layout) {
        return false;
    }
    WindowState &state = m_windows[window];
    if (!state.hasRestoreGeometry) {
        state.restoreGeometry = window->frameGeometry();
        state.hasRestoreGeometry = true;
    }
    SZ::ZoneSet sorted = zones;
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
    return place(window, ZoneTarget{key, desktop, layout->id, sorted});
}

void SchmancyZones::moveActiveWindow(SZ::Direction direction, bool extend)
{
    Window *window = workspace()->activeWindow();
    if (!isEligible(window)) {
        return;
    }
    LogicalOutput *output = window->output();
    const QString key = outputKey(output);
    const QString desktop = desktopId(m_config.settings.spanZonesAcrossMonitors ? workspace()->activeOutput() : output);
    const SZ::Layout *layout = layoutFor(key, desktop);
    if (!layout) {
        return;
    }
    const QList<QRectF> rects = layout->zoneRects(workArea(key));
    const WindowState state = m_windows.value(window);
    const bool zonedHere = state.target.isValid() && state.target.output == key && state.target.layout == layout->id && state.target.desktop == desktop;

    ZoneTarget target{key, desktop, layout->id, {}};
    const SZ::ZoneSet underWindow = zonedHere ? SZ::ZoneSet{} : SZ::zonesFromPoint(rects, window->frameGeometry().center(), 0, m_config.settings.overlapAlgorithm);
    if (!underWindow.isEmpty()) {
        // First press on a free window: snap it into the zone it is over.
        target.zones = {underWindow.first()};
    } else if (extend && zonedHere) {
        target.zones = SZ::extendInDirection(rects, state.target.zones, direction);
    } else if (!m_config.settings.moveWindowsBasedOnPosition && (direction == SZ::Direction::Left || direction == SZ::Direction::Right)) {
        target.zones = SZ::zoneByIndex(rects.size(), zonedHere ? state.target.zones : SZ::ZoneSet{}, direction);
    } else {
        const QRectF from = zonedHere ? SZ::combinedRect(rects, state.target.zones) : QRectF(window->frameGeometry());
        const int zone = SZ::zoneInDirection(rects, from, direction);
        if (zone >= 0) {
            target.zones = {zone};
        } else if (m_config.settings.moveWindowAcrossMonitors && !m_config.settings.spanZonesAcrossMonitors) {
            // Continue onto the nearest monitor in that direction.
            LogicalOutput *best = nullptr;
            double bestDistance = std::numeric_limits<double>::max();
            const QPointF centre = output->geometryF().center();
            const auto outputs = workspace()->outputs();
            for (LogicalOutput *candidate : outputs) {
                if (candidate == output) {
                    continue;
                }
                const QPointF delta = candidate->geometryF().center() - centre;
                double primary = 0;
                switch (direction) {
                case SZ::Direction::Left:
                    primary = -delta.x();
                    break;
                case SZ::Direction::Right:
                    primary = delta.x();
                    break;
                case SZ::Direction::Up:
                    primary = -delta.y();
                    break;
                case SZ::Direction::Down:
                    primary = delta.y();
                    break;
                }
                if (primary > 0 && primary < bestDistance) {
                    bestDistance = primary;
                    best = candidate;
                }
            }
            if (best) {
                const QString otherKey = outputKey(best);
                const QString otherDesktop = desktopId(best);
                if (const SZ::Layout *otherLayout = layoutFor(otherKey, otherDesktop)) {
                    const QList<QRectF> otherRects = otherLayout->zoneRects(workArea(otherKey));
                    int otherZone = SZ::zoneInDirection(otherRects, from, direction);
                    if (otherZone < 0 && !otherRects.isEmpty()) {
                        otherZone = 0;
                    }
                    if (otherZone >= 0) {
                        target = ZoneTarget{otherKey, otherDesktop, otherLayout->id, {otherZone}};
                    }
                }
            }
        }
    }
    if (target.zones.isEmpty()) {
        return;
    }
    WindowState &stored = m_windows[window];
    if (!stored.hasRestoreGeometry) {
        stored.restoreGeometry = window->frameGeometry();
        stored.hasRestoreGeometry = true;
    }
    place(window, target);
}

bool SchmancyZones::setLayout(const QString &output, const QString &desktop, const QString &layoutId)
{
    const SZ::Layout *layout = m_config.layout(layoutId);
    if (!layout || output.isEmpty()) {
        return false;
    }
    m_config.assign(output, desktop, layoutId);
    saveConfig();
    reflowWindows(false);
    if (m_config.settings.flashZonesOnQuickSwitch) {
        flashZones();
    }
    return true;
}

void SchmancyZones::switchActiveOutputLayout(int quickKey)
{
    if (!m_config.settings.quickLayoutSwitch) {
        return;
    }
    const QString layoutId = m_config.quickKeys.value(quickKey);
    if (layoutId.isEmpty()) {
        return;
    }
    LogicalOutput *output = workspace()->activeOutput();
    setLayout(outputKey(output), desktopId(output), layoutId);
}

void SchmancyZones::cycleZoneWindows(bool forward)
{
    if (!m_config.settings.windowSwitching) {
        return;
    }
    Window *active = workspace()->activeWindow();
    const auto it = m_windows.constFind(active);
    if (!active || it == m_windows.constEnd() || !it->target.isValid()) {
        return;
    }
    QList<Window *> group; // bottom to top
    const auto stacking = workspace()->stackingOrder();
    for (Window *window : stacking) {
        const auto other = m_windows.constFind(window);
        if (other != m_windows.constEnd() && other->target == it->target && window->isOnCurrentDesktop() && !window->isMinimized()) {
            group.append(window);
        }
    }
    if (group.size() < 2) {
        return;
    }
    Window *next = nullptr;
    if (forward) {
        next = group.first(); // bring the bottom-most to the front
    } else {
        const int index = group.indexOf(active);
        next = group[(index - 1 + group.size()) % group.size()];
    }
    workspace()->activateWindow(next, true);
    workspace()->raiseWindow(next);
}

void SchmancyZones::flashZones()
{
    QList<OverlayScreen> screens = overlayScreens(true);
    if (!m_config.settings.layoutNameLabel) {
        for (OverlayScreen &screen : screens) {
            screen.label.clear();
        }
    }
    m_overlay->flash(screens, appearance(), m_config.settings.layoutNameLabelDuration);
}

void SchmancyZones::launchEditor()
{
    QString editor = QStandardPaths::findExecutable(QStringLiteral("schmancyzones-editor"));
    if (editor.isEmpty()) {
        editor = QStringLiteral(SCHMANCYZONES_EDITOR_PATH);
    }
    if (!QProcess::startDetached(editor, {})) {
        qCWarning(SZ_LOG) << "cannot start" << editor;
    }
}

QJsonArray SchmancyZones::outputsInfo() const
{
    QJsonArray array;
    const auto outputs = workspace()->outputs();
    for (LogicalOutput *output : outputs) {
        const QString desktop = desktopId(output);
        const QString key = outputKey(output);
        const SZ::Layout *layout = layoutFor(key, desktop);
        array.append(QJsonObject{
            {QStringLiteral("name"), output->name()},
            {QStringLiteral("description"), output->description()},
            {QStringLiteral("key"), key},
            {QStringLiteral("geometry"), rectToJson(output->geometryF())},
            {QStringLiteral("workArea"), rectToJson(workArea(key))},
            {QStringLiteral("scale"), output->scale()},
            {QStringLiteral("desktop"), desktop},
            {QStringLiteral("layout"), layout ? layout->id : QString()},
        });
    }
    return array;
}

QJsonArray SchmancyZones::windowsInfo() const
{
    QJsonArray array;
    const auto windows = workspace()->windows();
    for (Window *window : windows) {
        if (window->isDeleted() || window->isInternal() || !window->isNormalWindow()) {
            continue;
        }
        QJsonObject object{
            {QStringLiteral("id"), window->internalId().toString(QUuid::WithoutBraces)},
            {QStringLiteral("class"), window->resourceClass()},
            {QStringLiteral("caption"), window->caption()},
            {QStringLiteral("geometry"), rectToJson(window->frameGeometry())},
            {QStringLiteral("output"), window->output() ? window->output()->name() : QString()},
            {QStringLiteral("opacity"), window->opacity()},
            {QStringLiteral("active"), window == workspace()->activeWindow()},
        };
        const auto it = m_windows.constFind(window);
        if (it != m_windows.constEnd() && it->target.isValid()) {
            object.insert(QStringLiteral("zone"), targetToJson(it->target));
        }
        array.append(object);
    }
    return array;
}

QJsonObject SchmancyZones::dragInfo() const
{
    return QJsonObject{
        {QStringLiteral("dragging"), !m_drag.window.isNull()},
        {QStringLiteral("active"), m_drag.active},
        {QStringLiteral("output"), m_drag.output},
        {QStringLiteral("layout"), m_drag.layout},
        {QStringLiteral("highlighted"), zonesToJson(m_drag.highlight.zones())},
        {QStringLiteral("overlayVisible"), m_overlay->isVisible()},
        {QStringLiteral("electricBorderMaximize"), options->electricBorderMaximize()},
    };
}
