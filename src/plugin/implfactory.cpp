// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Factory of the implementation library (schmancyzones-impl-<id>.so). KWin does not load this
// directly: the loader plugin (loader.cpp) finds the current implementation and creates it.
#include "schmancyzones.h"

#include "plugin.h"

using namespace KWin;

class KWIN_EXPORT SchmancyZonesFactory : public PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid)
    Q_INTERFACES(KWin::PluginFactory)

public:
    explicit SchmancyZonesFactory() = default;

    std::unique_ptr<Plugin> create() const override
    {
        return std::make_unique<SchmancyZones>();
    }
};

#include "implfactory.moc"
