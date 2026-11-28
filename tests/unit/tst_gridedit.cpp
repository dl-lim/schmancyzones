// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gridedit.h"

#include <QTest>

using namespace SZ;

namespace
{
Layout single()
{
    Layout layout = Templates::columns(1);
    layout.showSpacing = false;
    return layout;
}

QList<QRectF> rects(const Layout &layout)
{
    Layout copy = layout;
    copy.showSpacing = false;
    return copy.zoneRects(QRectF(0, 0, 1000, 1000));
}

bool fuzzyEqual(const QRectF &a, const QRectF &b)
{
    return std::abs(a.x() - b.x()) < 0.01 && std::abs(a.y() - b.y()) < 0.01 && std::abs(a.width() - b.width()) < 0.01 && std::abs(a.height() - b.height()) < 0.01;
}
}

class TestGridEdit : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void splitVertically()
    {
        Layout layout = single();
        QVERIFY(GridEdit::splitZone(layout, 0, Qt::Vertical, 0.3));
        QVERIFY(layout.isValid());
        QCOMPARE(layout.zoneCount(), 2);
        const auto r = rects(layout);
        QVERIFY(fuzzyEqual(r[0], QRectF(0, 0, 300, 1000)));
        QVERIFY(fuzzyEqual(r[1], QRectF(300, 0, 700, 1000)));
    }

    void splitHorizontally()
    {
        Layout layout = single();
        QVERIFY(GridEdit::splitZone(layout, 0, Qt::Horizontal, 0.25));
        QVERIFY(layout.isValid());
        const auto r = rects(layout);
        QVERIFY(fuzzyEqual(r[0], QRectF(0, 0, 1000, 250)));
        QVERIFY(fuzzyEqual(r[1], QRectF(0, 250, 1000, 750)));
    }

    void splitOnlyAffectsTargetZone()
    {
        // Two columns, then split the right one horizontally: the left stays one tall zone.
        Layout layout = single();
        QVERIFY(GridEdit::splitZone(layout, 0, Qt::Vertical, 0.5));
        QVERIFY(GridEdit::splitZone(layout, 1, Qt::Horizontal, 0.5));
        QVERIFY(layout.isValid());
        QCOMPARE(layout.zoneCount(), 3);
        const auto r = rects(layout);
        QVERIFY(fuzzyEqual(r[0], QRectF(0, 0, 500, 1000)));
        QVERIFY(fuzzyEqual(r[1], QRectF(500, 0, 500, 500)));
        QVERIFY(fuzzyEqual(r[2], QRectF(500, 500, 500, 500)));
    }

    void splitReusesExistingBoundary()
    {
        Layout layout = Templates::grid(4); // 2x2
        QVERIFY(GridEdit::mergeZones(layout, {0, 1})); // top row is one zone again
        QCOMPARE(layout.columns.size(), 2); // the bottom row still needs the column boundary
        QVERIFY(GridEdit::splitZone(layout, 0, Qt::Vertical, 0.5));
        QCOMPARE(layout.columns.size(), 2);
        QCOMPARE(layout.zoneCount(), 4);
    }

    void splitRejectsEdgesAndBadZones()
    {
        Layout layout = single();
        QVERIFY(!GridEdit::splitZone(layout, 0, Qt::Vertical, 0.001));
        QVERIFY(!GridEdit::splitZone(layout, 0, Qt::Vertical, 0.999));
        QVERIFY(!GridEdit::splitZone(layout, 3, Qt::Vertical, 0.5));
        QVERIFY(GridEdit::splitZone(layout, 0, Qt::Vertical, 0.5));
        // Zone 0 now spans 0..0.5: a split at 0.7 is outside it.
        QVERIFY(!GridEdit::splitZone(layout, 0, Qt::Vertical, 0.7));
        // Too close to the existing boundary.
        QVERIFY(!GridEdit::splitZone(layout, 1, Qt::Vertical, 0.505));
    }

    void mergeExpandsToRectangle()
    {
        Layout layout = Templates::grid(9); // 3x3
        // Merging diagonal corners 0 and 4 must take in 1 and 3 too.
        QVERIFY(GridEdit::mergeZones(layout, {0, 4}));
        QVERIFY(layout.isValid());
        QCOMPARE(layout.zoneCount(), 6);
        const auto r = rects(layout);
        QVERIFY(fuzzyEqual(r[0], QRectF(0, 0, 1000.0 * 2 / 3, 1000.0 * 2 / 3)));
    }

    void mergeWholeRowDropsColumns()
    {
        Layout layout = Templates::columns(3);
        QVERIFY(GridEdit::mergeZones(layout, {0, 1, 2}));
        QCOMPARE(layout.zoneCount(), 1);
        QCOMPARE(layout.columns.size(), 1);
        QVERIFY(layout.isValid());
    }

    void mergeNeedsTwoZones()
    {
        Layout layout = Templates::columns(3);
        QVERIFY(!GridEdit::mergeZones(layout, {1}));
        QVERIFY(!GridEdit::mergeZones(layout, {1, 7}));
        QCOMPARE(layout.zoneCount(), 3);
    }

    void moveDivider()
    {
        Layout layout = Templates::columns(2);
        QVERIFY(GridEdit::moveDivider(layout, Qt::Vertical, 1, 0.7));
        auto r = rects(layout);
        QVERIFY(fuzzyEqual(r[0], QRectF(0, 0, 700, 1000)));
        // Clamped to keep the right column at least 5% wide.
        QVERIFY(GridEdit::moveDivider(layout, Qt::Vertical, 1, 0.999, 0.05));
        r = rects(layout);
        QVERIFY(fuzzyEqual(r[1], QRectF(950, 0, 50, 1000)));
        QVERIFY(!GridEdit::moveDivider(layout, Qt::Vertical, 0, 0.5));
        QVERIFY(!GridEdit::moveDivider(layout, Qt::Vertical, 2, 0.5));

        Layout rows = Templates::rows(2);
        QVERIFY(GridEdit::moveDivider(rows, Qt::Horizontal, 1, 0.2));
        QVERIFY(fuzzyEqual(rects(rows)[0], QRectF(0, 0, 1000, 200)));
    }

    void dividersForDrawing()
    {
        Layout layout = Templates::priorityGrid(4); // 3 columns, right column split into two rows
        const auto list = GridEdit::dividers(layout);
        int vertical = 0, horizontal = 0;
        for (const auto &divider : list) {
            if (divider.line == Qt::Vertical) {
                ++vertical;
                QCOMPARE(divider.start, 0.0);
                QCOMPARE(divider.end, 1.0);
            } else {
                ++horizontal;
                QCOMPARE(divider.index, 1);
                QCOMPARE(divider.position, 0.5);
                QCOMPARE(divider.start, 0.75); // only across the right column
                QCOMPARE(divider.end, 1.0);
            }
        }
        QCOMPARE(vertical, 2);
        QCOMPARE(horizontal, 1);
    }

    void zonesRenumberedInReadingOrder()
    {
        Layout layout = single();
        QVERIFY(GridEdit::splitZone(layout, 0, Qt::Horizontal, 0.5));
        QVERIFY(GridEdit::splitZone(layout, 1, Qt::Vertical, 0.5)); // bottom row split
        QVERIFY(GridEdit::splitZone(layout, 0, Qt::Vertical, 0.5)); // top row split
        const QList<QList<int>> expected{{0, 1}, {2, 3}};
        QCOMPARE(layout.cells, expected);
    }
};

QTEST_GUILESS_MAIN(TestGridEdit)
#include "tst_gridedit.moc"
