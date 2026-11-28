// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "schmancyzones.h"

#include "plugin.h"

using namespace KWin;

class KWIN_EXPORT SchmancyZonesFactory : public PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KWin::PluginFactory)

public:
    explicit SchmancyZonesFactory() = default;

    std::unique_ptr<Plugin> create() const override
    {
        return std::make_unique<SchmancyZones>();
    }
};

#include "main.moc"
