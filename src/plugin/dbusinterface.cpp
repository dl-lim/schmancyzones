// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "dbusinterface.h"

#include "schmancyzones.h"

#include <QDBusConnection>
#include <QJsonDocument>

namespace
{
const QString s_service = QStringLiteral("org.kde.schmancyzones");
const QString s_path = QStringLiteral("/SchmancyZones");

QString compact(const QJsonArray &array)
{
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

QString compact(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}
}

DBusInterface::DBusInterface(SchmancyZones *zones)
    : m_zones(zones)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.registerObject(s_path, this, QDBusConnection::ExportScriptableSlots);
    bus.registerService(s_service);
}

DBusInterface::~DBusInterface()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterService(s_service);
    bus.unregisterObject(s_path);
}

QString DBusInterface::version() const
{
    return QStringLiteral(SCHMANCYZONES_VERSION);
}

QString DBusInterface::buildId() const
{
    return QStringLiteral(SCHMANCYZONES_BUILD_ID);
}

QString DBusInterface::configPath() const
{
    return SZ::Config::defaultPath();
}

void DBusInterface::reloadConfig()
{
    m_zones->reloadConfig();
}

QString DBusInterface::outputs() const
{
    return compact(m_zones->outputsInfo());
}

QString DBusInterface::windows() const
{
    return compact(m_zones->windowsInfo());
}

QString DBusInterface::dragState() const
{
    return compact(m_zones->dragInfo());
}

bool DBusInterface::moveWindowToZones(const QString &windowId, const QString &zones)
{
    SZ::ZoneSet set;
    const auto parts = zones.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        bool ok = false;
        const int zone = part.trimmed().toInt(&ok);
        if (!ok) {
            return false;
        }
        set.append(zone);
    }
    return m_zones->moveWindowToZones(windowId, set);
}

bool DBusInterface::setLayout(const QString &output, const QString &desktop, const QString &layoutId)
{
    return m_zones->setLayout(output, desktop, layoutId);
}

void DBusInterface::moveActiveWindow(const QString &direction, bool extend)
{
    const QString d = direction.toLower();
    SZ::Direction value;
    if (d == QLatin1String("left")) {
        value = SZ::Direction::Left;
    } else if (d == QLatin1String("right")) {
        value = SZ::Direction::Right;
    } else if (d == QLatin1String("up")) {
        value = SZ::Direction::Up;
    } else if (d == QLatin1String("down")) {
        value = SZ::Direction::Down;
    } else {
        return;
    }
    m_zones->moveActiveWindow(value, extend);
}

void DBusInterface::switchLayout(int quickKey)
{
    m_zones->switchActiveOutputLayout(quickKey);
}

void DBusInterface::cycleZoneWindows(bool forward)
{
    m_zones->cycleZoneWindows(forward);
}

void DBusInterface::flashZones()
{
    m_zones->flashZones();
}
