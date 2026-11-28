// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "layout.h"

#include <QJsonArray>
#include <QTest>

using namespace SZ;

class TestLayout : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void columnsSpacing()
    {
        Layout layout = Templates::columns(3);
        layout.spacing = 10;
        const QList<QRectF> rects = layout.zoneRects(QRectF(0, 0, 1000, 500));
        QCOMPARE(rects.size(), 3);
        QCOMPARE(rects[0].left(), 10.0);
        QCOMPARE(rects[0].top(), 10.0);
        QCOMPARE(rects[0].bottom(), 490.0);
        QCOMPARE(rects[2].right(), 990.0);
        QCOMPARE(rects[0].right(), 330.0); // (1000 - 4 gaps) / 3 = 320 wide
        // Exactly one gap between neighbours.
        QVERIFY(qFuzzyCompare(rects[1].left() - rects[0].right(), 10.0));
        QVERIFY(qFuzzyCompare(rects[2].left() - rects[1].right(), 10.0));
        // Equal widths.
        QVERIFY(qFuzzyCompare(rects[0].width(), rects[1].width()));
        QVERIFY(qFuzzyCompare(rects[1].width(), rects[2].width()));
    }

    void spacingDisabled()
    {
        Layout layout = Templates::priorityGrid(3);
        layout.showSpacing = false;
        const QList<QRectF> rects = layout.zoneRects(QRectF(0, 0, 1000, 500));
        QCOMPARE(rects[0], QRectF(0, 0, 250, 500));
        QCOMPARE(rects[1], QRectF(250, 0, 500, 500));
        QCOMPARE(rects[2], QRectF(750, 0, 250, 500));
    }

    void workAreaOffset()
    {
        Layout layout = Templates::columns(2);
        layout.showSpacing = false;
        const QList<QRectF> rects = layout.zoneRects(QRectF(1920, 30, 2560, 1410));
        QCOMPARE(rects[0], QRectF(1920, 30, 1280, 1410));
        QCOMPARE(rects[1], QRectF(3200, 30, 1280, 1410));
    }

    void mergedCells()
    {
        Layout layout = Templates::priorityGrid(4);
        layout.showSpacing = false;
        QCOMPARE(layout.zoneCount(), 4);
        const QList<QRectF> rects = layout.zoneRects(QRectF(0, 0, 1000, 1000));
        QCOMPARE(rects[0], QRectF(0, 0, 250, 1000)); // spans both rows
        QCOMPARE(rects[1], QRectF(250, 0, 500, 1000)); // spans both rows
        QCOMPARE(rects[2], QRectF(750, 0, 250, 500));
        QCOMPARE(rects[3], QRectF(750, 500, 250, 500));
    }

    void gridTemplateMatchesFancyZones()
    {
        const Layout layout = Templates::grid(5);
        QCOMPARE(layout.rows.size(), 2);
        QCOMPARE(layout.columns.size(), 3);
        const QList<QList<int>> expected{{0, 1, 2}, {3, 4, 4}};
        QCOMPARE(layout.cells, expected);
        QCOMPARE(layout.zoneCount(), 5);
        QVERIFY(layout.isValid());
    }

    void horizontalAndVerticalDefaults()
    {
        Layout horizontal = Templates::horizontal();
        horizontal.showSpacing = false;
        QCOMPARE(horizontal.zoneCount(), 6);
        auto rects = horizontal.zoneRects(QRectF(0, 0, 2400, 1000));
        QCOMPARE(rects[0], QRectF(0, 0, 800, 500));
        QCOMPARE(rects[5], QRectF(1600, 500, 800, 500));

        Layout vertical = Templates::vertical();
        vertical.showSpacing = false;
        QCOMPARE(vertical.zoneCount(), 6);
        rects = vertical.zoneRects(QRectF(0, 0, 1000, 2400));
        QCOMPARE(rects[0], QRectF(0, 0, 500, 800));
        QCOMPARE(rects[5], QRectF(500, 1600, 500, 800));
    }

    void priorityGridFallsBackToGrid()
    {
        const Layout layout = Templates::priorityGrid(12);
        QCOMPARE(layout.zoneCount(), 12);
        QVERIFY(layout.isValid());
    }

    void allPriorityGridsValid()
    {
        for (int i = 1; i <= 11; ++i) {
            const Layout layout = Templates::priorityGrid(i);
            QString error;
            QVERIFY2(layout.isValid(&error), qPrintable(error));
            QCOMPARE(layout.zoneCount(), i);
        }
    }

    void rejectsNonRectangularZone()
    {
        Layout layout = Templates::grid(4);
        layout.cells = {{0, 1}, {1, 1}};
        QString error;
        QVERIFY(!layout.isValid(&error));
        QVERIFY(error.contains(QStringLiteral("not rectangular")));
        QVERIFY(layout.zoneRects(QRectF(0, 0, 100, 100)).isEmpty());
    }

    void rejectsMissingIndex()
    {
        Layout layout = Templates::grid(4);
        layout.cells = {{0, 2}, {0, 2}};
        QVERIFY(!layout.isValid());
    }

    void rejectsMismatchedCells()
    {
        Layout layout = Templates::columns(3);
        layout.cells = {{0, 1}};
        QVERIFY(!layout.isValid());
    }

    void canvasRects()
    {
        Layout layout;
        layout.id = QStringLiteral("c");
        layout.type = LayoutType::Canvas;
        layout.zones = {CanvasZone{0, 0, 0.5, 1}, CanvasZone{0.25, 0.25, 0.5, 0.5}};
        const QList<QRectF> rects = layout.zoneRects(QRectF(100, 0, 1000, 800));
        QCOMPARE(rects[0], QRectF(100, 0, 500, 800));
        QCOMPARE(rects[1], QRectF(350, 200, 500, 400));
    }

    void jsonRoundTrip()
    {
        for (const Layout &layout : Templates::defaults()) {
            QString error;
            const auto parsed = Layout::fromJson(layout.toJson(), &error);
            QVERIFY2(parsed.has_value(), qPrintable(error));
            QCOMPARE(*parsed, layout);
        }
    }

    void jsonWithoutCellsNumbersCells()
    {
        const QJsonObject object{
            {QStringLiteral("id"), QStringLiteral("x")},
            {QStringLiteral("type"), QStringLiteral("grid")},
            {QStringLiteral("rows"), QJsonArray{1, 1}},
            {QStringLiteral("columns"), QJsonArray{1, 3}},
        };
        const auto parsed = Layout::fromJson(object);
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->zoneCount(), 4);
        const QList<QList<int>> expected{{0, 1}, {2, 3}};
        QCOMPARE(parsed->cells, expected);
    }

    void jsonRejectsUnknownType()
    {
        QString error;
        QVERIFY(!Layout::fromJson(QJsonObject{{QStringLiteral("id"), QStringLiteral("x")}, {QStringLiteral("type"), QStringLiteral("hex")}}, &error));
        QVERIFY(error.contains(QStringLiteral("hex")));
    }
};

QTEST_GUILESS_MAIN(TestLayout)
#include "tst_layout.moc"
