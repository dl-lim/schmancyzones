// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "editorbackend.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("schmancyzones-editor"));
    app.setApplicationDisplayName(QStringLiteral("SchmancyZones"));
    app.setApplicationVersion(QStringLiteral(SCHMANCYZONES_VERSION));
    app.setDesktopFileName(QStringLiteral("schmancyzones-editor"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("view-grid")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Layout editor and settings for SchmancyZones"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption configOption(QStringLiteral("config"), QStringLiteral("Configuration file to edit."), QStringLiteral("path"), SZ::Config::defaultPath());
    const QCommandLineOption screenshotOption(QStringLiteral("screenshot"), QStringLiteral("Render the window to an image and exit (for tests)."), QStringLiteral("path"));
    const QCommandLineOption pageOption(QStringLiteral("page"), QStringLiteral("Start on page: layouts or settings."), QStringLiteral("page"), QStringLiteral("layouts"));
    parser.addOptions({configOption, screenshotOption, pageOption});
    parser.process(app);

    EditorBackend backend(parser.value(configOption));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("startPage"), parser.value(pageOption));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral(SCHMANCYZONES_EDITOR_QML_URL)));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    if (parser.isSet(screenshotOption)) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const QString path = parser.value(screenshotOption);
        QTimer::singleShot(1500, &app, [window, path] {
            const bool ok = window && window->grabWindow().save(path);
            QCoreApplication::exit(ok ? 0 : 2);
        });
    }
    return app.exec();
}
