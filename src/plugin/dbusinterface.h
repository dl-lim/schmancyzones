// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>

class SchmancyZones;

/**
 * org.kde.schmancyzones on the session bus, object /SchmancyZones.
 * Used by the layout editor, by scripts, and by the integration tests.
 * Structured results are returned as JSON strings.
 */
class DBusInterface : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.schmancyzones")

public:
    explicit DBusInterface(SchmancyZones *zones);
    ~DBusInterface() override;

public Q_SLOTS:
    Q_SCRIPTABLE QString version() const;
    /// Changes with every build: shows which implementation is running.
    Q_SCRIPTABLE QString buildId() const;
    Q_SCRIPTABLE QString configPath() const;
    Q_SCRIPTABLE void reloadConfig();
    Q_SCRIPTABLE QString outputs() const;
    Q_SCRIPTABLE QString windows() const;
    Q_SCRIPTABLE QString dragState() const;
    /// @p zones is a comma-separated list of zone indices, e.g. "0,1".
    Q_SCRIPTABLE bool moveWindowToZones(const QString &windowId, const QString &zones);
    Q_SCRIPTABLE bool setLayout(const QString &output, const QString &desktop, const QString &layoutId);
    Q_SCRIPTABLE void moveActiveWindow(const QString &direction, bool extend);
    Q_SCRIPTABLE void switchLayout(int quickKey);
    Q_SCRIPTABLE void cycleZoneWindows(bool forward);
    Q_SCRIPTABLE void flashZones();

private:
    SchmancyZones *m_zones;
};
