// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace SZ
{

namespace
{

struct BoolField {
    const char *key;
    bool Settings::*member;
};

const BoolField s_boolFields[] = {
    {"shiftDrag", &Settings::shiftDrag},
    {"mouseSwitch", &Settings::mouseSwitch},
    {"middleClickSpan", &Settings::middleClickSpan},
    {"makeDraggedWindowTransparent", &Settings::makeDraggedWindowTransparent},
    {"restoreSize", &Settings::restoreSize},
    {"showZonesOnAllMonitors", &Settings::showZonesOnAllMonitors},
    {"spanZonesAcrossMonitors", &Settings::spanZonesAcrossMonitors},
    {"displayChangeMoveWindows", &Settings::displayChangeMoveWindows},
    {"layoutChangeMoveWindows", &Settings::layoutChangeMoveWindows},
    {"appLastZoneMoveWindows", &Settings::appLastZoneMoveWindows},
    {"allowChildWindows", &Settings::allowChildWindows},
    {"disableKwinEdgeSnapping", &Settings::disableKwinEdgeSnapping},
    {"moveWindowsBasedOnPosition", &Settings::moveWindowsBasedOnPosition},
    {"moveWindowAcrossMonitors", &Settings::moveWindowAcrossMonitors},
    {"quickLayoutSwitch", &Settings::quickLayoutSwitch},
    {"flashZonesOnQuickSwitch", &Settings::flashZonesOnQuickSwitch},
    {"windowSwitching", &Settings::windowSwitching},
    {"showZoneNumber", &Settings::showZoneNumber},
    {"useAccentColour", &Settings::useAccentColour},
    {"layoutNameLabel", &Settings::layoutNameLabel},
};

struct ColorField {
    const char *key;
    QColor Settings::*member;
};

const ColorField s_colorFields[] = {
    {"zoneColor", &Settings::zoneColor},
    {"zoneBorderColor", &Settings::zoneBorderColor},
    {"zoneHighlightColor", &Settings::zoneHighlightColor},
    {"zoneNumberColor", &Settings::zoneNumberColor},
};

} // namespace

QString overlapAlgorithmToString(OverlapAlgorithm algorithm)
{
    switch (algorithm) {
    case OverlapAlgorithm::Smallest:
        return QStringLiteral("smallest");
    case OverlapAlgorithm::Largest:
        return QStringLiteral("largest");
    case OverlapAlgorithm::Positional:
        return QStringLiteral("positional");
    case OverlapAlgorithm::ClosestCenter:
        return QStringLiteral("closestCentre");
    }
    return QStringLiteral("smallest");
}

OverlapAlgorithm overlapAlgorithmFromString(const QString &value)
{
    if (value == QLatin1String("largest")) {
        return OverlapAlgorithm::Largest;
    }
    if (value == QLatin1String("positional")) {
        return OverlapAlgorithm::Positional;
    }
    if (value == QLatin1String("closestCentre") || value == QLatin1String("closestCenter")) {
        return OverlapAlgorithm::ClosestCenter;
    }
    return OverlapAlgorithm::Smallest;
}

bool Settings::isExcluded(const QString &windowClass) const
{
    for (const QString &pattern : excludedApps) {
        const QString trimmed = pattern.trimmed();
        if (!trimmed.isEmpty() && windowClass.contains(trimmed, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

Settings Settings::withAccent(const QColor &accent) const
{
    Settings result = *this;
    if (useAccentColour && accent.isValid()) {
        result.zoneHighlightColor = accent;
        result.zoneColor = accent.lighter(130);
        result.zoneBorderColor = accent.lighter(175);
    }
    return result;
}

QJsonObject Settings::toJson() const
{
    QJsonObject object;
    for (const BoolField &field : s_boolFields) {
        object[QLatin1String(field.key)] = this->*field.member;
    }
    for (const ColorField &field : s_colorFields) {
        object[QLatin1String(field.key)] = (this->*field.member).name(QColor::HexRgb).toUpper();
    }
    object[QStringLiteral("zoneHighlightOpacity")] = zoneHighlightOpacity;
    object[QStringLiteral("layoutNameLabelDuration")] = layoutNameLabelDuration;
    object[QStringLiteral("overlapAlgorithm")] = overlapAlgorithmToString(overlapAlgorithm);
    object[QStringLiteral("excludedApps")] = QJsonArray::fromStringList(excludedApps);
    return object;
}

Settings Settings::fromJson(const QJsonObject &object)
{
    Settings settings;
    for (const BoolField &field : s_boolFields) {
        settings.*field.member = object.value(QLatin1String(field.key)).toBool(settings.*field.member);
    }
    for (const ColorField &field : s_colorFields) {
        const QColor color(object.value(QLatin1String(field.key)).toString());
        if (color.isValid()) {
            settings.*field.member = color;
        }
    }
    settings.zoneHighlightOpacity = std::clamp(object.value(QStringLiteral("zoneHighlightOpacity")).toInt(settings.zoneHighlightOpacity), 0, 100);
    settings.layoutNameLabelDuration = std::max(0, object.value(QStringLiteral("layoutNameLabelDuration")).toInt(settings.layoutNameLabelDuration));
    if (object.contains(QStringLiteral("overlapAlgorithm"))) {
        settings.overlapAlgorithm = overlapAlgorithmFromString(object.value(QStringLiteral("overlapAlgorithm")).toString());
    }
    settings.excludedApps.clear();
    for (const QJsonValue &value : object.value(QStringLiteral("excludedApps")).toArray()) {
        if (!value.toString().trimmed().isEmpty()) {
            settings.excludedApps.append(value.toString().trimmed());
        }
    }
    return settings;
}

Config Config::defaults()
{
    Config config;
    config.layouts = Templates::defaults();
    config.defaultLayout = Templates::horizontal().id;
    config.defaultPortraitLayout = Templates::vertical().id;
    for (int i = 0; i < config.layouts.size() && i < 9; ++i) {
        config.quickKeys.insert(i + 1, config.layouts[i].id);
    }
    return config;
}

const Layout *Config::layout(const QString &id) const
{
    for (const Layout &layout : layouts) {
        if (layout.id == id) {
            return &layout;
        }
    }
    return nullptr;
}

const Layout *Config::layoutFor(const QString &output, const QString &desktop, bool portrait) const
{
    const Assignment *outputWide = nullptr;
    for (const Assignment &assignment : assignments) {
        if (assignment.output != output) {
            continue;
        }
        if (!desktop.isEmpty() && assignment.desktop == desktop) {
            if (const Layout *found = layout(assignment.layout)) {
                return found;
            }
        } else if (assignment.desktop.isEmpty()) {
            outputWide = &assignment;
        }
    }
    if (outputWide) {
        if (const Layout *found = layout(outputWide->layout)) {
            return found;
        }
    }
    if (portrait) {
        if (const Layout *found = layout(defaultPortraitLayout)) {
            return found;
        }
    }
    if (const Layout *found = layout(defaultLayout)) {
        return found;
    }
    return layouts.isEmpty() ? nullptr : &layouts.first();
}

void Config::assign(const QString &output, const QString &desktop, const QString &layoutId)
{
    for (Assignment &assignment : assignments) {
        if (assignment.output == output && assignment.desktop == desktop) {
            assignment.layout = layoutId;
            return;
        }
    }
    assignments.append(Assignment{output, desktop, layoutId});
}

QJsonObject Config::toJson() const
{
    QJsonObject object;
    object[QStringLiteral("version")] = s_version;
    object[QStringLiteral("settings")] = settings.toJson();
    object[QStringLiteral("defaultLayout")] = defaultLayout;
    object[QStringLiteral("defaultPortraitLayout")] = defaultPortraitLayout;

    QJsonArray layoutArray;
    for (const Layout &layout : layouts) {
        layoutArray.append(layout.toJson());
    }
    object[QStringLiteral("layouts")] = layoutArray;

    QJsonArray assignmentArray;
    for (const Assignment &assignment : assignments) {
        assignmentArray.append(QJsonObject{
            {QStringLiteral("output"), assignment.output},
            {QStringLiteral("desktop"), assignment.desktop},
            {QStringLiteral("layout"), assignment.layout},
        });
    }
    object[QStringLiteral("assignments")] = assignmentArray;

    QJsonObject keys;
    for (auto it = quickKeys.cbegin(); it != quickKeys.cend(); ++it) {
        keys[QString::number(it.key())] = it.value();
    }
    object[QStringLiteral("quickKeys")] = keys;
    return object;
}

Config Config::fromJson(const QJsonObject &object, QStringList *warnings)
{
    Config config;
    QJsonObject settingsObject = object.value(QStringLiteral("settings")).toObject();
    const int version = object.value(QStringLiteral("version")).toInt(1);
    if (version < 5 && settingsObject.value(QStringLiteral("zoneBorderColor")).toString().compare(QLatin1String("#4E2382"), Qt::CaseInsensitive) == 0) {
        settingsObject.remove(QStringLiteral("zoneBorderColor")); // version 4's dark purple default
    }
    if (version < 2) {
        // Version 1 wrote the old FancyZones-blue defaults into every file. Replace values that
        // are still those defaults so existing installs get the new look; keep anything customised.
        const struct {
            const char *key;
            QJsonValue oldDefault;
        } oldDefaults[] = {
            {"zoneColor", QStringLiteral("#AACDFF")},
            {"zoneBorderColor", QStringLiteral("#FFFFFF")},
            {"zoneHighlightColor", QStringLiteral("#008CFF")},
            {"zoneNumberColor", QStringLiteral("#000000")},
            {"zoneHighlightOpacity", 50},
        };
        for (const auto &field : oldDefaults) {
            const QString key = QLatin1String(field.key);
            const QJsonValue value = settingsObject.value(key);
            const bool sameNumber = value.isDouble() && field.oldDefault.isDouble() && value.toDouble() == field.oldDefault.toDouble();
            const bool sameColour = value.isString() && value.toString().compare(field.oldDefault.toString(), Qt::CaseInsensitive) == 0;
            if (sameNumber || sameColour) {
                settingsObject.remove(key);
            }
        }
    }
    config.settings = Settings::fromJson(settingsObject);

    for (const QJsonValue &value : object.value(QStringLiteral("layouts")).toArray()) {
        QString error;
        if (auto layout = Layout::fromJson(value.toObject(), &error)) {
            if (config.layout(layout->id)) {
                if (warnings) {
                    warnings->append(QStringLiteral("duplicate layout id '%1' ignored").arg(layout->id));
                }
                continue;
            }
            config.layouts.append(*layout);
        } else if (warnings) {
            warnings->append(error);
        }
    }
    if (config.layouts.isEmpty()) {
        config.layouts = Templates::defaults();
        if (warnings) {
            warnings->append(QStringLiteral("no valid layouts; using the built-in templates"));
        }
    }

    for (const QJsonValue &value : object.value(QStringLiteral("assignments")).toArray()) {
        const QJsonObject item = value.toObject();
        const Assignment assignment{
            item.value(QStringLiteral("output")).toString(),
            item.value(QStringLiteral("desktop")).toString(),
            item.value(QStringLiteral("layout")).toString(),
        };
        if (assignment.output.isEmpty() || !config.layout(assignment.layout)) {
            if (warnings) {
                warnings->append(QStringLiteral("assignment for output '%1' refers to unknown layout '%2'").arg(assignment.output, assignment.layout));
            }
            continue;
        }
        config.assignments.append(assignment);
    }

    const QJsonObject keys = object.value(QStringLiteral("quickKeys")).toObject();
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        bool ok = false;
        const int key = it.key().toInt(&ok);
        if (ok && key >= 0 && key <= 9 && config.layout(it.value().toString())) {
            config.quickKeys.insert(key, it.value().toString());
        }
    }

    config.defaultLayout = object.value(QStringLiteral("defaultLayout")).toString();
    config.defaultPortraitLayout = object.value(QStringLiteral("defaultPortraitLayout")).toString();

    if (version < 4) {
        // Add the Horizontal and Vertical layouts, and make them the defaults unless the user
        // had chosen a default other than the old built-in one.
        const Layout added[] = {Templates::horizontal(), Templates::vertical()};
        for (int i = 0; i < 2; ++i) {
            if (!config.layout(added[i].id)) {
                config.layouts.insert(std::min(i, int(config.layouts.size())), added[i]);
            }
        }
        if (config.defaultLayout.isEmpty() || config.defaultLayout == QLatin1String("priority-grid-3")) {
            config.defaultLayout = Templates::horizontal().id;
        }
        if (config.defaultPortraitLayout.isEmpty()) {
            config.defaultPortraitLayout = Templates::vertical().id;
        }
    }

    if (!config.layout(config.defaultLayout)) {
        config.defaultLayout = config.layouts.first().id;
    }
    if (!config.layout(config.defaultPortraitLayout)) {
        config.defaultPortraitLayout = config.layout(Templates::vertical().id) ? Templates::vertical().id : config.defaultLayout;
    }
    return config;
}

QString Config::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/schmancyzones/config.json");
}

Config Config::load(const QString &path, QStringList *warnings)
{
    QFile file(path);
    if (!file.exists()) {
        return defaults();
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (warnings) {
            warnings->append(QStringLiteral("cannot read %1: %2").arg(path, file.errorString()));
        }
        return defaults();
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (warnings) {
            warnings->append(QStringLiteral("cannot parse %1: %2").arg(path, parseError.errorString()));
        }
        return defaults();
    }
    return fromJson(document.object(), warnings);
}

bool Config::save(const QString &path, QString *error) const
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path); // atomic replace, so readers never see a half-written file
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace SZ
