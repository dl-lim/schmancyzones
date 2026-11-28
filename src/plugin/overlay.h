// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "config.h"

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QTimer>

#include <memory>

class QQmlEngine;
class QQmlComponent;
class QQuickWindow;

/// What to draw on one monitor. All rectangles are in global (compositor) coordinates.
struct OverlayScreen {
    QRectF geometry;
    QList<QRectF> zones;
    SZ::ZoneSet highlighted;
    QRectF target;
    QString label;
};

/// Draws zones in transparent, input-transparent internal windows, one per monitor.
class Overlay : public QObject
{
    Q_OBJECT

public:
    explicit Overlay(QObject *parent = nullptr);
    ~Overlay() override;

    void show(const QList<OverlayScreen> &screens, const SZ::Settings &settings);
    /// Show briefly, then hide (used after switching layouts).
    void flash(const QList<OverlayScreen> &screens, const SZ::Settings &settings, int durationMs);
    void hide();
    bool isVisible() const;

private:
    QQuickWindow *window(int index);

    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QQmlComponent> m_component;
    QList<QPointer<QQuickWindow>> m_windows;
    QTimer m_flashTimer;
    bool m_visible = false;
};
