// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The plugin KWin loads. KWin keeps a plugin's library in memory for its whole session, so a
// new build of the same file would never run without restarting KWin. This loader stays the
// same; the real code lives in schmancyzones-impl-<id>.so, whose name changes with every build.
// Unloading and loading the plugin therefore picks up whatever implementation is installed now.
#include "plugin.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QPluginLoader>

#include <dlfcn.h>

Q_LOGGING_CATEGORY(SZ_LOADER, "schmancyzones.loader", QtInfoMsg)

using namespace KWin;

namespace
{

QString loaderDirectory()
{
    Dl_info info;
    if (dladdr(reinterpret_cast<void *>(&loaderDirectory), &info) && info.dli_fname) {
        return QFileInfo(QFile::decodeName(info.dli_fname)).absolutePath();
    }
    return {};
}

QString implementationPath()
{
    QString directory = qEnvironmentVariable("SCHMANCYZONES_IMPL_DIR");
    if (directory.isEmpty()) {
        directory = QDir(loaderDirectory()).absoluteFilePath(QStringLiteral(SCHMANCYZONES_IMPL_RELATIVE_DIR));
    }
    const QDir dir(directory);

    // The install writes the current implementation's file name to "current".
    QFile current(dir.filePath(QStringLiteral("current")));
    if (current.open(QIODevice::ReadOnly)) {
        const QString name = QString::fromUtf8(current.readAll()).trimmed();
        if (!name.isEmpty() && dir.exists(name)) {
            return dir.absoluteFilePath(name);
        }
    }
    // Otherwise the newest implementation present.
    const QFileInfoList files = dir.entryInfoList({QStringLiteral("schmancyzones-impl-*.so")}, QDir::Files, QDir::Time);
    return files.isEmpty() ? QString() : files.first().absoluteFilePath();
}

} // namespace

class KWIN_EXPORT SchmancyZonesLoader : public PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KWin::PluginFactory)

public:
    explicit SchmancyZonesLoader() = default;

    std::unique_ptr<Plugin> create() const override
    {
        const QString path = implementationPath();
        if (path.isEmpty()) {
            qCWarning(SZ_LOADER) << "no SchmancyZones implementation found";
            return nullptr;
        }
        // Never unloaded: plugins created by this library may still be alive, and a new
        // build arrives under a new file name anyway.
        auto *library = new QPluginLoader(path);
        library->setLoadHints(QLibrary::PreventUnloadHint);
        auto *factory = qobject_cast<PluginFactory *>(library->instance());
        if (!factory) {
            qCWarning(SZ_LOADER) << "cannot load" << path << library->errorString();
            return nullptr;
        }
        qCInfo(SZ_LOADER) << "loading" << path;
        return factory->create();
    }
};

#include "loader.moc"
