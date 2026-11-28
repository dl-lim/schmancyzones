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
        QCOMPARE(config.defaultLayout, QStringLiteral("priority-grid-3"));
        const Layout *layout = config.layoutFor(QStringLiteral("DP-1"), QStringLiteral("desk"));
        QVERIFY(layout);
        QCOMPARE(layout->id, config.defaultLayout);
        QCOMPARE(config.quickKeys.value(1), config.layouts.first().id);
    }

    void assignmentPrecedence()
    {
        Config config = Config::defaults();
        config.assign(QStringLiteral("DP-2"), QString(), QStringLiteral("columns-3"));
        config.assign(QStringLiteral("DP-2"), QStringLiteral("desk-2"), QStringLiteral("rows-3"));

        QCOMPARE(config.layoutFor(QStringLiteral("DP-2"), QStringLiteral("desk-1"))->id, QStringLiteral("columns-3"));
        QCOMPARE(config.layoutFor(QStringLiteral("DP-2"), QStringLiteral("desk-2"))->id, QStringLiteral("rows-3"));
        QCOMPARE(config.layoutFor(QStringLiteral("HDMI-A-1"), QStringLiteral("desk-2"))->id, QStringLiteral("priority-grid-3"));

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
