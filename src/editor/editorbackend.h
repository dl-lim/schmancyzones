// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "config.h"

#include <QObject>
#include <QSizeF>
#include <QVariant>

/**
 * Model behind the layout editor. Holds an in-memory copy of the configuration;
 * nothing is written until save(). Geometry handed to QML is normalised (0..1)
 * against the selected monitor's work area, spacing included, so the preview
 * matches what the plugin will produce.
 */
class EditorBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY layoutsChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QVariantList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(int screenIndex READ screenIndex WRITE setScreenIndex NOTIFY screensChanged)
    Q_PROPERTY(double previewAspect READ previewAspect NOTIFY screensChanged)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool pluginRunning READ pluginRunning NOTIFY screensChanged)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit EditorBackend(const QString &configPath, QObject *parent = nullptr);

    QVariantList layouts() const;
    int currentIndex() const
    {
        return m_current;
    }
    void setCurrentIndex(int index);
    QVariantMap current() const;
    QVariantList screens() const
    {
        return m_screens;
    }
    int screenIndex() const
    {
        return m_screenIndex;
    }
    void setScreenIndex(int index);
    double previewAspect() const;
    QVariantMap settings() const;
    bool dirty() const
    {
        return m_dirty;
    }
    bool pluginRunning() const
    {
        return m_pluginRunning;
    }
    QString configPath() const
    {
        return m_path;
    }
    QString lastError() const
    {
        return m_lastError;
    }

    const SZ::Config &config() const
    {
        return m_config;
    }

    // Layout list
    Q_INVOKABLE void newLayout(const QString &kind, int zoneCount);
    Q_INVOKABLE void duplicateCurrent();
    Q_INVOKABLE void removeCurrent();
    Q_INVOKABLE void setName(const QString &name);
    Q_INVOKABLE void setSpacing(int spacing);
    Q_INVOKABLE void setShowSpacing(bool show);
    Q_INVOKABLE void setSensitivityRadius(int radius);
    Q_INVOKABLE void setQuickKey(int key); // -1 clears
    /// Default for monitors without an assigned layout: landscape, or portrait when @p portrait.
    Q_INVOKABLE void makeDefault(bool portrait);

    // Grid editing; x/y are preview coordinates (0..1)
    Q_INVOKABLE bool splitZone(int zone, bool verticalLine, double x, double y);
    Q_INVOKABLE bool splitZoneHalf(int zone, bool verticalLine);
    Q_INVOKABLE bool deleteZone(int zone); // grid: merge into a neighbour
    Q_INVOKABLE bool mergeZones(const QVariantList &zones);
    Q_INVOKABLE QVariantList zoneRange(int from, int to) const;
    Q_INVOKABLE int zoneAt(double x, double y) const;
    Q_INVOKABLE void moveDivider(bool verticalLine, int index, double previewPosition);

    // Canvas editing; fractions of the work area
    Q_INVOKABLE int addCanvasZone();
    Q_INVOKABLE void setCanvasZone(int zone, double x, double y, double width, double height);
    Q_INVOKABLE void removeCanvasZone(int zone);

    // Monitors
    Q_INVOKABLE void refreshScreens();
    Q_INVOKABLE void applyToScreen(bool currentDesktopOnly);

    // Settings and persistence
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);    Q_INVOKABLE bool save();
    Q_INVOKABLE void revert();

Q_SIGNALS:
    void layoutsChanged();
    void currentChanged();
    void screensChanged();
    void settingsChanged();
    void dirtyChanged();
    void lastErrorChanged();

private:
    SZ::Layout *currentLayout();
    const SZ::Layout *currentLayout() const;
    QSizeF previewSize() const;
    QList<QRectF> previewRects() const; // normalised
    QString uniqueId(const QString &base) const;
    void markDirty();
    void notifyLayoutChanged();

    QString m_path;
    SZ::Config m_config;
    int m_current = 0;
    QVariantList m_screens;
    int m_screenIndex = 0;
    bool m_dirty = false;
    bool m_pluginRunning = false;
    QString m_lastError;
};
