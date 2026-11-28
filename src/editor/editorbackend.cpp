// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "editorbackend.h"

#include "gridedit.h"
#include "zoneengine.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QUuid>

#include <climits>

namespace
{
const QString s_service = QStringLiteral("org.kde.schmancyzones");
const QString s_path = QStringLiteral("/SchmancyZones");
const QString s_interface = QStringLiteral("org.kde.schmancyzones");

QVariantMap rectToMap(const QRectF &rect)
{
    return {
        {QStringLiteral("x"), rect.x()},
        {QStringLiteral("y"), rect.y()},
        {QStringLiteral("width"), rect.width()},
        {QStringLiteral("height"), rect.height()},
    };
}
}

EditorBackend::EditorBackend(const QString &configPath, QObject *parent)
    : QObject(parent)
    , m_path(configPath)
{
    QStringList warnings;
    m_config = SZ::Config::load(m_path, &warnings);
    if (!warnings.isEmpty()) {
        m_lastError = warnings.join(QLatin1Char('\n'));
    }
    refreshScreens();
    // Start on the layout the selected monitor uses.
    if (!m_screens.isEmpty()) {
        const QString layoutId = m_screens.value(m_screenIndex).toMap().value(QStringLiteral("layout")).toString();
        for (int i = 0; i < m_config.layouts.size(); ++i) {
            if (m_config.layouts[i].id == layoutId) {
                m_current = i;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Properties

QVariantList EditorBackend::layouts() const
{
    QVariantList list;
    for (const SZ::Layout &layout : m_config.layouts) {
        int quickKey = -1;
        for (auto it = m_config.quickKeys.cbegin(); it != m_config.quickKeys.cend(); ++it) {
            if (it.value() == layout.id) {
                quickKey = it.key();
            }
        }
        list.append(QVariantMap{
            {QStringLiteral("id"), layout.id},
            {QStringLiteral("name"), layout.name},
            {QStringLiteral("type"), layout.type == SZ::LayoutType::Grid ? QStringLiteral("grid") : QStringLiteral("canvas")},
            {QStringLiteral("zoneCount"), layout.zoneCount()},
            {QStringLiteral("quickKey"), quickKey},
            {QStringLiteral("isDefault"), layout.id == m_config.defaultLayout},
            {QStringLiteral("isPortraitDefault"), layout.id == m_config.defaultPortraitLayout},
        });
    }
    return list;
}

void EditorBackend::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_config.layouts.size() || index == m_current) {
        return;
    }
    m_current = index;
    Q_EMIT currentChanged();
}

SZ::Layout *EditorBackend::currentLayout()
{
    return (m_current >= 0 && m_current < m_config.layouts.size()) ? &m_config.layouts[m_current] : nullptr;
}

const SZ::Layout *EditorBackend::currentLayout() const
{
    return (m_current >= 0 && m_current < m_config.layouts.size()) ? &m_config.layouts[m_current] : nullptr;
}

QSizeF EditorBackend::previewSize() const
{
    const QVariantMap screen = m_screens.value(m_screenIndex).toMap();
    const QSizeF size(screen.value(QStringLiteral("width")).toDouble(), screen.value(QStringLiteral("height")).toDouble());
    return size.isEmpty() ? QSizeF(1920, 1080) : size;
}

double EditorBackend::previewAspect() const
{
    const QSizeF size = previewSize();
    return size.width() / size.height();
}

QList<QRectF> EditorBackend::previewRects() const
{
    const SZ::Layout *layout = currentLayout();
    if (!layout) {
        return {};
    }
    const QSizeF size = previewSize();
    QList<QRectF> rects = layout->zoneRects(QRectF(QPointF(0, 0), size));
    for (QRectF &rect : rects) {
        rect = QRectF(rect.x() / size.width(), rect.y() / size.height(), rect.width() / size.width(), rect.height() / size.height());
    }
    return rects;
}

QVariantMap EditorBackend::current() const
{
    const SZ::Layout *layout = currentLayout();
    if (!layout) {
        return {};
    }
    QVariantList zones;
    const QList<QRectF> rects = previewRects();
    const QSizeF screenSize = previewSize();
    for (int i = 0; i < rects.size(); ++i) {
        QVariantMap zone = rectToMap(rects[i]);
        zone.insert(QStringLiteral("index"), i);
        // Size the window will get on the selected monitor, in (logical) pixels.
        zone.insert(QStringLiteral("pixelWidth"), qRound(rects[i].width() * screenSize.width()));
        zone.insert(QStringLiteral("pixelHeight"), qRound(rects[i].height() * screenSize.height()));
        zones.append(zone);
    }

    // Divider handles in preview coordinates: the middle of the gap between zones.
    QVariantList dividers;
    if (layout->type == SZ::LayoutType::Grid) {
        const QSizeF size = previewSize();
        const double gap = layout->showSpacing ? layout->spacing : 0;
        const double innerWidth = std::max(1.0, size.width() - gap * (layout->columns.size() + 1));
        const double innerHeight = std::max(1.0, size.height() - gap * (layout->rows.size() + 1));
        const QList<double> colEdges = SZ::GridEdit::edges(layout->columns);
        const QList<double> rowEdges = SZ::GridEdit::edges(layout->rows);
        auto colPixel = [&](int k) {
            return gap * k + gap / 2 + colEdges[k] * innerWidth;
        };
        auto rowPixel = [&](int k) {
            return gap * k + gap / 2 + rowEdges[k] * innerHeight;
        };
        auto rowStart = [&](double edge) {
            const int k = rowEdges.indexOf(edge);
            return k <= 0 ? 0.0 : rowPixel(k);
        };
        auto colStart = [&](double edge) {
            const int k = colEdges.indexOf(edge);
            return k <= 0 ? 0.0 : colPixel(k);
        };
        auto rowEnd = [&](double edge) {
            const int k = rowEdges.indexOf(edge);
            return k >= rowEdges.size() - 1 ? size.height() : rowPixel(k);
        };
        auto colEnd = [&](double edge) {
            const int k = colEdges.indexOf(edge);
            return k >= colEdges.size() - 1 ? size.width() : colPixel(k);
        };
        const auto list = SZ::GridEdit::dividers(*layout);
        for (const SZ::GridEdit::Divider &divider : list) {
            const bool vertical = divider.line == Qt::Vertical;
            const double position = vertical ? colPixel(divider.index) / size.width() : rowPixel(divider.index) / size.height();
            const double start = vertical ? rowStart(divider.start) / size.height() : colStart(divider.start) / size.width();
            const double end = vertical ? rowEnd(divider.end) / size.height() : colEnd(divider.end) / size.width();
            dividers.append(QVariantMap{
                {QStringLiteral("vertical"), vertical},
                {QStringLiteral("index"), divider.index},
                {QStringLiteral("position"), position},
                {QStringLiteral("start"), start},
                {QStringLiteral("end"), end},
            });
        }
    }

    int quickKey = -1;
    for (auto it = m_config.quickKeys.cbegin(); it != m_config.quickKeys.cend(); ++it) {
        if (it.value() == layout->id) {
            quickKey = it.key();
        }
    }

    QVariantList canvasZones;
    for (const SZ::CanvasZone &zone : layout->zones) {
        QVariantMap map = rectToMap(QRectF(zone.x, zone.y, zone.width, zone.height));
        map.insert(QStringLiteral("pixelWidth"), qRound(zone.width * screenSize.width()));
        map.insert(QStringLiteral("pixelHeight"), qRound(zone.height * screenSize.height()));
        canvasZones.append(map);
    }

    return {
        {QStringLiteral("id"), layout->id},
        {QStringLiteral("name"), layout->name},
        {QStringLiteral("type"), layout->type == SZ::LayoutType::Grid ? QStringLiteral("grid") : QStringLiteral("canvas")},
        {QStringLiteral("spacing"), layout->spacing},
        {QStringLiteral("showSpacing"), layout->showSpacing},
        {QStringLiteral("sensitivityRadius"), layout->sensitivityRadius},
        {QStringLiteral("zones"), zones},
        {QStringLiteral("canvasZones"), canvasZones},
        {QStringLiteral("dividers"), dividers},
        {QStringLiteral("quickKey"), quickKey},
        {QStringLiteral("isDefault"), layout->id == m_config.defaultLayout},
        {QStringLiteral("isPortraitDefault"), layout->id == m_config.defaultPortraitLayout},
    };
}

QVariantMap EditorBackend::settings() const
{
    return m_config.settings.toJson().toVariantMap();
}

// ---------------------------------------------------------------------------
// Helpers

void EditorBackend::markDirty()
{
    if (!m_dirty) {
        m_dirty = true;
        Q_EMIT dirtyChanged();
    }
}

void EditorBackend::notifyLayoutChanged()
{
    markDirty();
    Q_EMIT layoutsChanged();
    Q_EMIT currentChanged();
}

QString EditorBackend::uniqueId(const QString &base) const
{
    QString id = base;
    int suffix = 2;
    while (m_config.layout(id)) {
        id = QStringLiteral("%1-%2").arg(base).arg(suffix++);
    }
    return id;
}

// ---------------------------------------------------------------------------
// Layout list

void EditorBackend::newLayout(const QString &kind, int zoneCount)
{
    SZ::Layout layout;
    if (kind == QLatin1String("columns")) {
        layout = SZ::Templates::columns(zoneCount);
    } else if (kind == QLatin1String("rows")) {
        layout = SZ::Templates::rows(zoneCount);
    } else if (kind == QLatin1String("priority")) {
        layout = SZ::Templates::priorityGrid(zoneCount);
    } else if (kind == QLatin1String("focus")) {
        layout = SZ::Templates::focus(zoneCount);
    } else if (kind == QLatin1String("canvas")) {
        layout = SZ::Templates::blank();
        layout.zones = {SZ::CanvasZone{0.1, 0.1, 0.4, 0.5}};
        layout.name = QStringLiteral("Custom canvas");
    } else {
        layout = SZ::Templates::grid(zoneCount);
    }
    layout.id = uniqueId(QStringLiteral("custom-") + QUuid::createUuid().toString(QUuid::Id128).left(8));
    if (kind != QLatin1String("canvas")) {
        layout.name = QStringLiteral("Custom ") + layout.name;
    }
    m_config.layouts.append(layout);
    m_current = m_config.layouts.size() - 1;
    notifyLayoutChanged();
}

void EditorBackend::duplicateCurrent()
{
    const SZ::Layout *layout = currentLayout();
    if (!layout) {
        return;
    }
    SZ::Layout copy = *layout;
    copy.id = uniqueId(layout->id + QStringLiteral("-copy"));
    copy.name = layout->name + QStringLiteral(" (copy)");
    m_config.layouts.insert(m_current + 1, copy);
    ++m_current;
    notifyLayoutChanged();
}

void EditorBackend::removeCurrent()
{
    if (m_config.layouts.size() <= 1 || !currentLayout()) {
        return; // keep at least one layout
    }
    const QString id = m_config.layouts.takeAt(m_current).id;
    m_config.assignments.removeIf([&id](const SZ::Assignment &assignment) {
        return assignment.layout == id;
    });
    for (auto it = m_config.quickKeys.begin(); it != m_config.quickKeys.end();) {
        it = it.value() == id ? m_config.quickKeys.erase(it) : std::next(it);
    }
    if (m_config.defaultLayout == id) {
        m_config.defaultLayout = m_config.layouts.first().id;
    }
    if (m_config.defaultPortraitLayout == id) {
        m_config.defaultPortraitLayout = m_config.defaultLayout;
    }
    m_current = std::min(m_current, int(m_config.layouts.size()) - 1);
    notifyLayoutChanged();
    Q_EMIT screensChanged();
}

void EditorBackend::setName(const QString &name)
{
    SZ::Layout *layout = currentLayout();
    if (layout && !name.trimmed().isEmpty() && layout->name != name.trimmed()) {
        layout->name = name.trimmed();
        notifyLayoutChanged();
    }
}

void EditorBackend::setSpacing(int spacing)
{
    SZ::Layout *layout = currentLayout();
    if (layout && spacing >= 0 && layout->spacing != spacing) {
        layout->spacing = spacing;
        notifyLayoutChanged();
    }
}

void EditorBackend::setShowSpacing(bool show)
{
    SZ::Layout *layout = currentLayout();
    if (layout && layout->showSpacing != show) {
        layout->showSpacing = show;
        notifyLayoutChanged();
    }
}

void EditorBackend::setSensitivityRadius(int radius)
{
    SZ::Layout *layout = currentLayout();
    if (layout && radius >= 0 && layout->sensitivityRadius != radius) {
        layout->sensitivityRadius = radius;
        notifyLayoutChanged();
    }
}

void EditorBackend::setQuickKey(int key)
{
    const SZ::Layout *layout = currentLayout();
    if (!layout) {
        return;
    }
    for (auto it = m_config.quickKeys.begin(); it != m_config.quickKeys.end();) {
        it = it.value() == layout->id ? m_config.quickKeys.erase(it) : std::next(it);
    }
    if (key >= 0 && key <= 9) {
        m_config.quickKeys.insert(key, layout->id); // replaces whatever had this key
    }
    notifyLayoutChanged();
}

void EditorBackend::makeDefault(bool portrait)
{
    if (const SZ::Layout *layout = currentLayout()) {
        (portrait ? m_config.defaultPortraitLayout : m_config.defaultLayout) = layout->id;
        notifyLayoutChanged();
        refreshScreens(); // monitors without an assignment may now use it
    }
}

// ---------------------------------------------------------------------------
// Grid editing

bool EditorBackend::splitZone(int zone, bool verticalLine, double x, double y)
{
    SZ::Layout *layout = currentLayout();
    if (!layout || layout->type != SZ::LayoutType::Grid) {
        return false;
    }
    const QList<QRectF> rects = previewRects();
    if (zone < 0 || zone >= rects.size()) {
        return false;
    }
    // Map the preview point inside the zone to the zone's span in layout fractions.
    const QList<double> colEdges = SZ::GridEdit::edges(layout->columns);
    const QList<double> rowEdges = SZ::GridEdit::edges(layout->rows);
    int minRow = INT_MAX, maxRow = -1, minCol = INT_MAX, maxCol = -1;
    for (int r = 0; r < layout->cells.size(); ++r) {
        for (int c = 0; c < layout->cells[r].size(); ++c) {
            if (layout->cells[r][c] == zone) {
                minRow = std::min(minRow, r);
                maxRow = std::max(maxRow, r);
                minCol = std::min(minCol, c);
                maxCol = std::max(maxCol, c);
            }
        }
    }
    const QRectF rect = rects[zone];
    double position;
    if (verticalLine) {
        const double t = std::clamp((x - rect.left()) / std::max(rect.width(), 1e-9), 0.0, 1.0);
        position = colEdges[minCol] + t * (colEdges[maxCol + 1] - colEdges[minCol]);
    } else {
        const double t = std::clamp((y - rect.top()) / std::max(rect.height(), 1e-9), 0.0, 1.0);
        position = rowEdges[minRow] + t * (rowEdges[maxRow + 1] - rowEdges[minRow]);
    }
    if (!SZ::GridEdit::splitZone(*layout, zone, verticalLine ? Qt::Vertical : Qt::Horizontal, position)) {
        return false;
    }
    notifyLayoutChanged();
    return true;
}

bool EditorBackend::splitZoneHalf(int zone, bool verticalLine)
{
    const QList<QRectF> rects = previewRects();
    if (zone < 0 || zone >= rects.size()) {
        return false;
    }
    // The zone's centre maps to the middle of its span.
    const QPointF centre = rects[zone].center();
    return splitZone(zone, verticalLine, centre.x(), centre.y());
}

bool EditorBackend::deleteZone(int zone)
{
    SZ::Layout *layout = currentLayout();
    if (!layout || layout->type != SZ::LayoutType::Grid || !SZ::GridEdit::removeZone(*layout, zone)) {
        return false;
    }
    notifyLayoutChanged();
    return true;
}

bool EditorBackend::mergeZones(const QVariantList &zones)
{
    SZ::Layout *layout = currentLayout();
    if (!layout) {
        return false;
    }
    QList<int> list;
    for (const QVariant &zone : zones) {
        list.append(zone.toInt());
    }
    if (!SZ::GridEdit::mergeZones(*layout, list)) {
        return false;
    }
    notifyLayoutChanged();
    return true;
}

QVariantList EditorBackend::zoneRange(int from, int to) const
{
    QVariantList result;
    const SZ::Layout *layout = currentLayout();
    if (!layout) {
        return result;
    }
    // Pixel rectangles: the engine's containment tolerance is in pixels.
    const auto range = SZ::combinedZoneRange(layout->zoneRects(QRectF(QPointF(0, 0), previewSize())), {from}, {to});
    for (int zone : range) {
        result.append(zone);
    }
    return result;
}

int EditorBackend::zoneAt(double x, double y) const
{
    const QList<QRectF> rects = previewRects();
    // Smallest zone containing the point (canvas zones may overlap).
    int best = -1;
    double bestArea = 0;
    for (int i = 0; i < rects.size(); ++i) {
        if (rects[i].contains(QPointF(x, y))) {
            const double area = rects[i].width() * rects[i].height();
            if (best < 0 || area < bestArea) {
                best = i;
                bestArea = area;
            }
        }
    }
    return best;
}

void EditorBackend::moveDivider(bool verticalLine, int index, double previewPosition)
{
    SZ::Layout *layout = currentLayout();
    if (!layout || layout->type != SZ::LayoutType::Grid) {
        return;
    }
    const QSizeF size = previewSize();
    const double gap = layout->showSpacing ? layout->spacing : 0;
    double fraction;
    if (verticalLine) {
        const double inner = std::max(1.0, size.width() - gap * (layout->columns.size() + 1));
        fraction = (previewPosition * size.width() - gap * index - gap / 2) / inner;
    } else {
        const double inner = std::max(1.0, size.height() - gap * (layout->rows.size() + 1));
        fraction = (previewPosition * size.height() - gap * index - gap / 2) / inner;
    }
    if (SZ::GridEdit::moveDivider(*layout, verticalLine ? Qt::Vertical : Qt::Horizontal, index, fraction)) {
        notifyLayoutChanged();
    }
}

// ---------------------------------------------------------------------------
// Canvas editing

int EditorBackend::addCanvasZone()
{
    SZ::Layout *layout = currentLayout();
    if (!layout || layout->type != SZ::LayoutType::Canvas) {
        return -1;
    }
    const double offset = 0.04 * (layout->zones.size() % 8);
    layout->zones.append(SZ::CanvasZone{0.1 + offset, 0.1 + offset, 0.4, 0.4});
    notifyLayoutChanged();
    return layout->zones.size() - 1;
}

void EditorBackend::setCanvasZone(int zone, double x, double y, double width, double height)
{
    SZ::Layout *layout = currentLayout();
    if (!layout || layout->type != SZ::LayoutType::Canvas || zone < 0 || zone >= layout->zones.size()) {
        return;
    }
    width = std::clamp(width, 0.02, 1.0);
    height = std::clamp(height, 0.02, 1.0);
    x = std::clamp(x, 0.0, 1.0 - width);
    y = std::clamp(y, 0.0, 1.0 - height);
    layout->zones[zone] = SZ::CanvasZone{x, y, width, height};
    notifyLayoutChanged();
}

void EditorBackend::removeCanvasZone(int zone)
{
    SZ::Layout *layout = currentLayout();
    if (!layout || layout->type != SZ::LayoutType::Canvas || zone < 0 || zone >= layout->zones.size()) {
        return;
    }
    layout->zones.removeAt(zone);
    notifyLayoutChanged();
}

// ---------------------------------------------------------------------------
// Monitors

void EditorBackend::refreshScreens()
{
    m_screens.clear();
    QDBusConnection bus = QDBusConnection::sessionBus();
    m_pluginRunning = bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(s_service);
    if (m_pluginRunning) {
        QDBusMessage call = QDBusMessage::createMethodCall(s_service, s_path, s_interface, QStringLiteral("outputs"));
        const QDBusReply<QString> reply = bus.call(call, QDBus::Block, 2000);
        if (reply.isValid()) {
            const QJsonArray outputs = QJsonDocument::fromJson(reply.value().toUtf8()).array();
            for (const QJsonValue &value : outputs) {
                const QJsonObject output = value.toObject();
                const QJsonObject area = output.value(QStringLiteral("workArea")).toObject();
                m_screens.append(QVariantMap{
                    {QStringLiteral("name"), output.value(QStringLiteral("name")).toString()},
                    {QStringLiteral("key"), output.value(QStringLiteral("key")).toString()},
                    {QStringLiteral("description"), output.value(QStringLiteral("description")).toString()},
                    {QStringLiteral("width"), area.value(QStringLiteral("width")).toDouble()},
                    {QStringLiteral("height"), area.value(QStringLiteral("height")).toDouble()},
                    {QStringLiteral("desktop"), output.value(QStringLiteral("desktop")).toString()},
                    {QStringLiteral("layout"), output.value(QStringLiteral("layout")).toString()},
                });
            }
        }
    }
    if (m_screens.isEmpty()) {
        // Plugin not running: fall back to what Qt knows about the monitors.
        const auto screens = QGuiApplication::screens();
        for (QScreen *screen : screens) {
            const SZ::Layout *layout = m_config.layoutFor(screen->name(), QString(), screen->availableGeometry().height() > screen->availableGeometry().width());
            m_screens.append(QVariantMap{
                {QStringLiteral("name"), screen->name()},
                {QStringLiteral("key"), m_config.settings.spanZonesAcrossMonitors ? QStringLiteral("*") : screen->name()},
                {QStringLiteral("description"), screen->model().isEmpty() ? screen->name() : screen->manufacturer() + QLatin1Char(' ') + screen->model()},
                {QStringLiteral("width"), screen->availableGeometry().width()},
                {QStringLiteral("height"), screen->availableGeometry().height()},
                {QStringLiteral("desktop"), QString()},
                {QStringLiteral("layout"), layout ? layout->id : QString()},
            });
        }
    }
    m_screenIndex = std::clamp(m_screenIndex, 0, std::max(0, int(m_screens.size()) - 1));
    Q_EMIT screensChanged();
    Q_EMIT currentChanged();
}

void EditorBackend::setScreenIndex(int index)
{
    if (index < 0 || index >= m_screens.size() || index == m_screenIndex) {
        return;
    }
    m_screenIndex = index;
    Q_EMIT screensChanged();
    Q_EMIT currentChanged();
}

void EditorBackend::applyToScreen(bool currentDesktopOnly)
{
    const SZ::Layout *layout = currentLayout();
    const QVariantMap screen = m_screens.value(m_screenIndex).toMap();
    if (!layout || screen.isEmpty()) {
        return;
    }
    const QString key = screen.value(QStringLiteral("key")).toString();
    if (key.isEmpty()) {
        return; // a screen without a connector name cannot be matched by the plugin
    }
    const QString desktop = currentDesktopOnly ? screen.value(QStringLiteral("desktop")).toString() : QString();
    if (!currentDesktopOnly) {
        // An output-wide assignment should win over older per-desktop ones.
        m_config.assignments.removeIf([&key](const SZ::Assignment &assignment) {
            return assignment.output == key && !assignment.desktop.isEmpty();
        });
    }
    m_config.assign(key, desktop, layout->id);
    QVariantMap updated = screen;
    updated.insert(QStringLiteral("layout"), layout->id);
    m_screens[m_screenIndex] = updated;
    markDirty();
    Q_EMIT screensChanged();
}

// ---------------------------------------------------------------------------
// Settings and persistence

void EditorBackend::setSetting(const QString &key, const QVariant &value)
{
    QJsonObject object = m_config.settings.toJson();
    if (key == QLatin1String("excludedApps") && value.typeId() == QMetaType::QString) {
        object.insert(key, QJsonArray::fromStringList(value.toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts)));
    } else {
        object.insert(key, QJsonValue::fromVariant(value));
    }
    const SZ::Settings updated = SZ::Settings::fromJson(object);
    if (updated == m_config.settings) {
        return;
    }
    const bool spanChanged = updated.spanZonesAcrossMonitors != m_config.settings.spanZonesAcrossMonitors;
    m_config.settings = updated;
    markDirty();
    Q_EMIT settingsChanged();
    if (spanChanged) {
        refreshScreens();
    }
}

bool EditorBackend::save()
{
    QString error;
    if (!m_config.save(m_path, &error)) {
        m_lastError = QStringLiteral("Could not save %1: %2").arg(m_path, error);
        Q_EMIT lastErrorChanged();
        return false;
    }
    m_dirty = false;
    Q_EMIT dirtyChanged();
    if (!m_lastError.isEmpty()) {
        m_lastError.clear();
        Q_EMIT lastErrorChanged();
    }
    // The plugin watches the file; ask it to reload as well in case the watch was missed.
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(s_service, s_path, s_interface, QStringLiteral("reloadConfig")));
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(s_service, s_path, s_interface, QStringLiteral("flashZones")));
    return true;
}

void EditorBackend::revert()
{
    m_config = SZ::Config::load(m_path);
    m_current = std::clamp(m_current, 0, int(m_config.layouts.size()) - 1);
    m_dirty = false;
    Q_EMIT dirtyChanged();
    Q_EMIT layoutsChanged();
    Q_EMIT currentChanged();
    Q_EMIT settingsChanged();
    refreshScreens();
}
