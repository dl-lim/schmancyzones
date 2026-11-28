// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using namespace SZ;

class TestConfig : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void defaultsAreUsable()
    {
        const Config config = Config::defaults();
        QVERIFY(!config.layouts.isEmpty());
        QCOMPARE(config.defaultLayout, QStringLiteral("grid-2x3"));
        QCOMPARE(config.defaultPortraitLayout, QStringLiteral("grid-3x2"));
        const Layout *layout = config.layoutFor(QStringLiteral("DP-1"), QStringLiteral("desk"));
        QVERIFY(layout);
        QCOMPARE(layout->id, config.defaultLayout);
        QCOMPARE(config.quickKeys.value(1), config.layouts.first().id);
    }

    void defaultFollowsOrientation()
    {
        Config config = Config::defaults();
        const Layout *landscape = config.layoutFor(QStringLiteral("DP-1"), QString(), false);
        const Layout *portrait = config.layoutFor(QStringLiteral("DP-2"), QString(), true);
        QCOMPARE(landscape->rows.size(), 2);
        QCOMPARE(landscape->columns.size(), 3);
        QCOMPARE(portrait->rows.size(), 3);
        QCOMPARE(portrait->columns.size(), 2);
        // An assignment wins over either default.
        config.assign(QStringLiteral("DP-2"), QString(), QStringLiteral("columns-3"));
        QCOMPARE(config.layoutFor(QStringLiteral("DP-2"), QString(), true)->id, QStringLiteral("columns-3"));
        QCOMPARE(config.layoutFor(QStringLiteral("DP-1"), QString(), true)->id, QStringLiteral("grid-3x2"));
    }

    void addsDefaultLayoutsToOlderFiles()
    {
        // A version 3 file from before the Horizontal/Vertical layouts, on the old default.
        QJsonObject object = Config::defaults().toJson();
        QJsonArray layouts;
        for (const Layout &layout : Config::defaults().layouts) {
            if (layout.id != QLatin1String("grid-2x3") && layout.id != QLatin1String("grid-3x2")) {
                layouts.append(layout.toJson());
            }
        }
        object[QStringLiteral("version")] = 3;
        object[QStringLiteral("layouts")] = layouts;
        object[QStringLiteral("defaultLayout")] = QStringLiteral("priority-grid-3");
        object.remove(QStringLiteral("defaultPortraitLayout"));

        Config config = Config::fromJson(object);
        QCOMPARE(config.layouts.at(0).id, QStringLiteral("grid-2x3"));
        QCOMPARE(config.layouts.at(1).id, QStringLiteral("grid-3x2"));
        QCOMPARE(config.defaultLayout, QStringLiteral("grid-2x3"));
        QCOMPARE(config.defaultPortraitLayout, QStringLiteral("grid-3x2"));

        // A default the user chose themselves is kept.
        object[QStringLiteral("defaultLayout")] = QStringLiteral("columns-3");
        config = Config::fromJson(object);
        QCOMPARE(config.defaultLayout, QStringLiteral("columns-3"));
        QCOMPARE(config.defaultPortraitLayout, QStringLiteral("grid-3x2"));
    }

    void assignmentPrecedence()
    {
        Config config = Config::defaults();
        config.assign(QStringLiteral("DP-2"), QString(), QStringLiteral("columns-3"));
        config.assign(QStringLiteral("DP-2"), QStringLiteral("desk-2"), QStringLiteral("rows-3"));

        QCOMPARE(config.layoutFor(QStringLiteral("DP-2"), QStringLiteral("desk-1"))->id, QStringLiteral("columns-3"));
        QCOMPARE(config.layoutFor(QStringLiteral("DP-2"), QStringLiteral("desk-2"))->id, QStringLiteral("rows-3"));
        QCOMPARE(config.layoutFor(QStringLiteral("HDMI-A-1"), QStringLiteral("desk-2"))->id, QStringLiteral("grid-2x3"));

        // Re-assigning replaces rather than duplicating.
        config.assign(QStringLiteral("DP-2"), QStringLiteral("desk-2"), QStringLiteral("grid-4"));
        QCOMPARE(config.assignments.size(), 2);
        QCOMPARE(config.layoutFor(QStringLiteral("DP-2"), QStringLiteral("desk-2"))->id, QStringLiteral("grid-4"));
    }

    void roundTripThroughDisk()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("nested/config.json"));

        Config config = Config::defaults();
        config.settings.shiftDrag = false;
        config.settings.overlapAlgorithm = OverlapAlgorithm::Positional;
        config.settings.zoneHighlightColor = QColor(QStringLiteral("#112233"));
        config.settings.excludedApps = {QStringLiteral("steam"), QStringLiteral("krunner")};
        config.assign(QStringLiteral("DP-2"), QString(), QStringLiteral("grid-4"));
        config.quickKeys.insert(0, QStringLiteral("blank"));

        QString error;
        QVERIFY2(config.save(path, &error), qPrintable(error));

        QStringList warnings;
        const Config loaded = Config::load(path, &warnings);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
        QCOMPARE(loaded.settings, config.settings);
        QCOMPARE(loaded.layouts, config.layouts);
        QCOMPARE(loaded.assignments, config.assignments);
        QCOMPARE(loaded.quickKeys, config.quickKeys);
        QCOMPARE(loaded.defaultLayout, config.defaultLayout);
    }

    void missingFileGivesDefaults()
    {
        QTemporaryDir dir;
        QStringList warnings;
        const Config config = Config::load(dir.filePath(QStringLiteral("nope.json")), &warnings);
        QVERIFY(warnings.isEmpty());
        QCOMPARE(config.layouts, Config::defaults().layouts);
    }

    void brokenFileGivesDefaultsWithWarning()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("config.json"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{ not json");
        file.close();
        QStringList warnings;
        const Config config = Config::load(path, &warnings);
        QCOMPARE(warnings.size(), 1);
        QVERIFY(!config.layouts.isEmpty());
    }

    void invalidEntriesAreDropped()
    {
        QJsonObject good = Templates::columns(2).toJson();
        QJsonObject bad = Templates::columns(2).toJson();
        bad[QStringLiteral("id")] = QStringLiteral("bad");
        bad[QStringLiteral("cells")] = QJsonArray{QJsonArray{0, 2}};
        const QJsonObject object{
            {QStringLiteral("layouts"), QJsonArray{good, bad, good}},
            {QStringLiteral("assignments"), QJsonArray{QJsonObject{{QStringLiteral("output"), QStringLiteral("DP-1")}, {QStringLiteral("layout"), QStringLiteral("missing")}}}},
            {QStringLiteral("quickKeys"), QJsonObject{{QStringLiteral("1"), QStringLiteral("columns-2")}, {QStringLiteral("2"), QStringLiteral("missing")}, {QStringLiteral("42"), QStringLiteral("columns-2")}}},
            {QStringLiteral("defaultLayout"), QStringLiteral("missing")},
            {QStringLiteral("version"), Config::s_version}, // no migrations: test the validation alone
        };
        QStringList warnings;
        const Config config = Config::fromJson(object, &warnings);
        QCOMPARE(config.layouts.size(), 1);
        QCOMPARE(config.assignments.size(), 0);
        QCOMPARE(config.quickKeys.size(), 1);
        QCOMPARE(config.defaultLayout, QStringLiteral("columns-2"));
        QCOMPARE(warnings.size(), 3); // bad layout, duplicate, bad assignment
    }

    void excludedApps()
    {
        Settings settings;
        settings.excludedApps = {QStringLiteral(" Steam "), QStringLiteral("")};
        QVERIFY(settings.isExcluded(QStringLiteral("steam")));
        QVERIFY(settings.isExcluded(QStringLiteral("steamwebhelper")));
        QVERIFY(!settings.isExcluded(QStringLiteral("firefox")));
    }

    void migratesOldDefaultColours()
    {
        // A version 1 file as the first release wrote it, with one colour customised.
        QJsonObject settings = Settings().toJson();
        settings[QStringLiteral("zoneColor")] = QStringLiteral("#aacdff");
        settings[QStringLiteral("zoneBorderColor")] = QStringLiteral("#FFFFFF");
        settings[QStringLiteral("zoneHighlightColor")] = QStringLiteral("#123456"); // user's choice
        settings[QStringLiteral("zoneNumberColor")] = QStringLiteral("#000000");
        settings[QStringLiteral("zoneHighlightOpacity")] = 50;
        QJsonObject object = Config::defaults().toJson();
        object[QStringLiteral("version")] = 1;
        object[QStringLiteral("settings")] = settings;

        const Config config = Config::fromJson(QJsonDocument::fromJson(QJsonDocument(object).toJson()).object());
        const Settings defaults;
        QCOMPARE(config.settings.zoneColor, defaults.zoneColor);
        QCOMPARE(config.settings.zoneBorderColor, defaults.zoneBorderColor);
        QCOMPARE(config.settings.zoneNumberColor, defaults.zoneNumberColor);
        QCOMPARE(config.settings.zoneHighlightOpacity, defaults.zoneHighlightOpacity);
        QCOMPARE(config.settings.zoneHighlightColor, QColor(QStringLiteral("#123456")));

        // Version 2 files keep version 1's values...
        object[QStringLiteral("version")] = 2;
        const Config v2 = Config::fromJson(object);
        QCOMPARE(v2.settings.zoneColor, QColor(QStringLiteral("#AACDFF")));

        // Version 4 files lose version 4's dark purple border default...
        settings[QStringLiteral("zoneBorderColor")] = QStringLiteral("#4E2382");
        object[QStringLiteral("settings")] = settings;
        object[QStringLiteral("version")] = 4;
        QCOMPARE(Config::fromJson(object).settings.zoneBorderColor, defaults.zoneBorderColor);
        QCOMPARE(defaults.zoneBorderColor, QColor(QStringLiteral("#E2D4F7")));

        // ...and version 5 files are taken as written.
        object[QStringLiteral("version")] = 5;
        QCOMPARE(Config::fromJson(object).settings.zoneBorderColor, QColor(QStringLiteral("#4E2382")));
    }

    void accentColours()
    {
        Settings settings;
        const QColor accent(108, 83, 166);
        QCOMPARE(settings.withAccent(accent).zoneHighlightColor, settings.zoneHighlightColor); // off by default
        settings.useAccentColour = true;
        const Settings themed = settings.withAccent(accent);
        QCOMPARE(themed.zoneHighlightColor, accent);
        QVERIFY(themed.zoneColor.lightness() > accent.lightness());
        QVERIFY(themed.zoneBorderColor.lightness() > themed.zoneColor.lightness()); // borders: pale tint
        QCOMPARE(settings.withAccent(QColor()).zoneHighlightColor, settings.zoneHighlightColor); // no accent known
    }

    void algorithmNames()
    {
        for (auto algorithm : {OverlapAlgorithm::Smallest, OverlapAlgorithm::Largest, OverlapAlgorithm::Positional, OverlapAlgorithm::ClosestCenter}) {
            QCOMPARE(overlapAlgorithmFromString(overlapAlgorithmToString(algorithm)), algorithm);
        }
        QCOMPARE(overlapAlgorithmFromString(QStringLiteral("closestCenter")), OverlapAlgorithm::ClosestCenter);
        QCOMPARE(overlapAlgorithmFromString(QStringLiteral("garbage")), OverlapAlgorithm::Smallest);
    }
};

QTEST_GUILESS_MAIN(TestConfig)
#include "tst_config.moc"
