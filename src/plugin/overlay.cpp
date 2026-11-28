// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "overlay.h"

#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>

Q_LOGGING_CATEGORY(SZ_OVERLAY, "schmancyzones.overlay", QtInfoMsg)

namespace
{
QVariantMap rectToMap(const QRectF &rect, const QPointF &origin)
{
    return {
        {QStringLiteral("x"), rect.x() - origin.x()},
        {QStringLiteral("y"), rect.y() - origin.y()},
        {QStringLiteral("width"), rect.width()},
        {QStringLiteral("height"), rect.height()},
    };
}
}

Overlay::Overlay(QObject *parent)
    : QObject(parent)
    , m_engine(std::make_unique<QQmlEngine>())
    , m_component(std::make_unique<QQmlComponent>(m_engine.get(), QUrl(QStringLiteral("qrc:/schmancyzones/overlay.qml"))))
{
    if (m_component->isError()) {
        qCWarning(SZ_OVERLAY) << "cannot load overlay:" << m_component->errorString();
    }
    m_flashTimer.setSingleShot(true);
    connect(&m_flashTimer, &QTimer::timeout, this, &Overlay::hide);
}

Overlay::~Overlay()
{
    for (const auto &window : std::as_const(m_windows)) {
        delete window.data();
    }
}

QQuickWindow *Overlay::window(int index)
{
    while (m_windows.size() <= index) {
        QObject *object = m_component->isReady() ? m_component->create() : nullptr;
        auto *window = qobject_cast<QQuickWindow *>(object);
        if (!window) {
            qCWarning(SZ_OVERLAY) << "overlay component did not create a window" << m_component->errorString();
            delete object;
            return nullptr;
        }
        m_windows.append(window);
    }
    return m_windows[index];
}

void Overlay::show(const QList<OverlayScreen> &screens, const SZ::Settings &settings)
{
    m_flashTimer.stop();
    for (int i = 0; i < screens.size(); ++i) {
        const OverlayScreen &screen = screens[i];
        QQuickWindow *w = window(i);
        if (!w) {
            return;
        }
        const QPointF origin = screen.geometry.topLeft();

        QVariantList zones;
        for (int index = 0; index < screen.zones.size(); ++index) {
            QVariantMap zone = rectToMap(screen.zones[index], origin);
            zone.insert(QStringLiteral("index"), index);
            zones.append(zone);
        }
        QVariantList highlighted;
        for (int index : screen.highlighted) {
            highlighted.append(index);
        }

        w->setProperty("zones", zones);
        w->setProperty("highlightedIndices", highlighted);
        w->setProperty("target", screen.target.isEmpty() ? QVariant::fromValue(nullptr) : QVariant(rectToMap(screen.target, origin)));
        w->setProperty("label", screen.label);
        w->setProperty("zoneColor", settings.zoneColor);
        w->setProperty("borderColor", settings.zoneBorderColor);
        w->setProperty("highlightColor", settings.zoneHighlightColor);
        w->setProperty("numberColor", settings.zoneNumberColor);
        w->setProperty("highlightOpacity", settings.zoneHighlightOpacity / 100.0);
        w->setProperty("showNumbers", settings.showZoneNumber);

        const QRect geometry = screen.geometry.toAlignedRect();
        if (w->geometry() != geometry) {
            w->setGeometry(geometry);
        }
        if (!w->isVisible()) {
            w->show();
        }
    }
    for (int i = screens.size(); i < m_windows.size(); ++i) {
        if (m_windows[i]) {
            m_windows[i]->hide();
        }
    }
    m_visible = !screens.isEmpty();
}

void Overlay::flash(const QList<OverlayScreen> &screens, const SZ::Settings &settings, int durationMs)
{
    show(screens, settings);
    m_flashTimer.start(std::max(durationMs, 1));
}

void Overlay::hide()
{
    m_flashTimer.stop();
    for (const auto &window : std::as_const(m_windows)) {
        if (window) {
            window->hide();
        }
    }
    m_visible = false;
}

bool Overlay::isVisible() const
{
    return m_visible;
}
