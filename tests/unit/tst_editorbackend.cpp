// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "editorbackend.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace SZ;

class TestEditorBackend : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QString path() const
    {
        return m_dir.filePath(QStringLiteral("config.json"));
    }

private Q_SLOTS:
    void init()
    {
        QFile::remove(path());
    }

    void startsFromDefaults()
    {
        EditorBackend backend(path());
        QCOMPARE(backend.layouts().size(), Config::defaults().layouts.size());
        QVERIFY(!backend.dirty());
        QVERIFY(!backend.screens().isEmpty()); // offscreen platform provides one screen
        QCOMPARE(backend.current().value(QStringLiteral("type")).toString(), QStringLiteral("grid"));
    }

    void createSplitMergeAndSave()
    {
        EditorBackend backend(path());
        QSignalSpy dirty(&backend, &EditorBackend::dirtyChanged);
        backend.newLayout(QStringLiteral("columns"), 1);
        QVERIFY(backend.dirty());
        QCOMPARE(dirty.count(), 1);
        const QString id = backend.current().value(QStringLiteral("id")).toString();
        QVERIFY(id.startsWith(QStringLiteral("custom-")));
        QCOMPARE(backend.current().value(QStringLiteral("zones")).toList().size(), 1);

        // Click in the middle of the only zone: vertical split at the click.
        QVERIFY(backend.splitZone(0, true, 0.5, 0.5));
        QCOMPARE(backend.current().value(QStringLiteral("zones")).toList().size(), 2);
        // Shift-click in the right zone: horizontal split.
        QVERIFY(backend.splitZone(1, false, 0.75, 0.3));
        QCOMPARE(backend.current().value(QStringLiteral("zones")).toList().size(), 3);
        QVERIFY(!backend.current().value(QStringLiteral("dividers")).toList().isEmpty());

        // Drag-select from zone 1 to zone 2 and merge them back.
        const QVariantList range = backend.zoneRange(1, 2);
        QCOMPARE(range.size(), 2);
        QVERIFY(backend.mergeZones(range));
        QCOMPARE(backend.current().value(QStringLiteral("zones")).toList().size(), 2);

        backend.setName(QStringLiteral("My split"));
        backend.setSensitivityRadius(35);
        backend.setQuickKey(7);
        backend.applyToScreen(false);
        backend.setSetting(QStringLiteral("excludedApps"), QStringLiteral("steam\nkrunner\n"));
        backend.setSetting(QStringLiteral("shiftDrag"), false);
        QVERIFY(backend.save());
        QVERIFY(!backend.dirty());

        const Config saved = Config::load(path());
        const Layout *layout = saved.layout(id);
        QVERIFY(layout);
        QCOMPARE(layout->name, QStringLiteral("My split"));
        QCOMPARE(layout->sensitivityRadius, 35);
        QCOMPARE(layout->zoneCount(), 2);
        QCOMPARE(saved.quickKeys.value(7), id);
        QCOMPARE(saved.settings.excludedApps, (QStringList{QStringLiteral("steam"), QStringLiteral("krunner")}));
        QVERIFY(!saved.settings.shiftDrag);
        const QString screenKey = backend.screens().first().toMap().value(QStringLiteral("key")).toString();
        if (screenKey.isEmpty()) {
            QCOMPARE(saved.assignments.size(), 0); // offscreen platform: unnamed screen cannot be assigned
        } else {
            QCOMPARE(saved.assignments.size(), 1);
            QCOMPARE(saved.assignments.first().layout, id);
        }
    }

    void splitInHalfAndPixelSizes()
    {
        EditorBackend backend(path());
        backend.newLayout(QStringLiteral("columns"), 1);
        backend.setShowSpacing(false);
        QVERIFY(backend.splitZoneHalf(0, true));
        QVERIFY(backend.splitZoneHalf(1, false));
        const QVariantList zones = backend.current().value(QStringLiteral("zones")).toList();
        QCOMPARE(zones.size(), 3);
        const QVariantMap screen = backend.screens().first().toMap();
        const int width = screen.value(QStringLiteral("width")).toInt();
        const int height = screen.value(QStringLiteral("height")).toInt();
        // Left half, full height; right half split top and bottom.
        QCOMPARE(zones[0].toMap().value(QStringLiteral("pixelWidth")).toInt(), qRound(width / 2.0));
        QCOMPARE(zones[0].toMap().value(QStringLiteral("pixelHeight")).toInt(), height);
        QCOMPARE(zones[1].toMap().value(QStringLiteral("pixelHeight")).toInt(), qRound(height / 2.0));
        QCOMPARE(zones[2].toMap().value(QStringLiteral("pixelWidth")).toInt(), qRound(width / 2.0));
        QVERIFY(!backend.splitZoneHalf(7, true));

        // Deleting the bottom-right zone lets the top-right one fill the right half again.
        QVERIFY(backend.deleteZone(2));
        const QVariantList after = backend.current().value(QStringLiteral("zones")).toList();
        QCOMPARE(after.size(), 2);
        QCOMPARE(after[1].toMap().value(QStringLiteral("pixelHeight")).toInt(), height);
        QVERIFY(backend.deleteZone(0));
        QVERIFY(!backend.deleteZone(0)); // the last zone stays
    }

    void moveDividerFromPreview()
    {
        EditorBackend backend(path());
        backend.newLayout(QStringLiteral("columns"), 2);
        backend.setShowSpacing(false);
        backend.moveDivider(true, 1, 0.25);
        const QVariantList zones = backend.current().value(QStringLiteral("zones")).toList();
        QVERIFY(qAbs(zones[0].toMap().value(QStringLiteral("width")).toDouble() - 0.25) < 0.001);
    }

    void canvasZones()
    {
        EditorBackend backend(path());
        backend.newLayout(QStringLiteral("canvas"), 1);
        QCOMPARE(backend.current().value(QStringLiteral("type")).toString(), QStringLiteral("canvas"));
        const int added = backend.addCanvasZone();
        QCOMPARE(added, 1);
        backend.setCanvasZone(added, 0.9, 0.9, 0.5, 0.5); // clamped back inside
        const QVariantMap zone = backend.current().value(QStringLiteral("canvasZones")).toList().at(added).toMap();
        QCOMPARE(zone.value(QStringLiteral("x")).toDouble(), 0.5);
        QCOMPARE(zone.value(QStringLiteral("y")).toDouble(), 0.5);
        backend.removeCanvasZone(0);
        QCOMPARE(backend.current().value(QStringLiteral("canvasZones")).toList().size(), 1);
        QVERIFY(!backend.splitZone(0, true, 0.5, 0.5)); // not a grid
    }

    void removeCleansReferences()
    {
        EditorBackend backend(path());
        backend.newLayout(QStringLiteral("grid"), 4);
        const QString id = backend.current().value(QStringLiteral("id")).toString();
        backend.setQuickKey(3);
        backend.makeDefault(false);
        backend.makeDefault(true);
        backend.applyToScreen(false);
        backend.removeCurrent();
        QVERIFY(!backend.config().layout(id));
        QVERIFY(!backend.config().quickKeys.values().contains(id));
        QVERIFY(backend.config().defaultLayout != id);
        QVERIFY(backend.config().defaultPortraitLayout != id);
        for (const auto &assignment : backend.config().assignments) {
            QVERIFY(assignment.layout != id);
        }
    }

    void revertDropsChanges()
    {
        EditorBackend backend(path());
        const int count = backend.layouts().size();
        backend.newLayout(QStringLiteral("rows"), 2);
        QCOMPARE(backend.layouts().size(), count + 1);
        backend.revert();
        QCOMPARE(backend.layouts().size(), count);
        QVERIFY(!backend.dirty());
    }
};

QTEST_MAIN(TestEditorBackend)
#include "tst_editorbackend.moc"
