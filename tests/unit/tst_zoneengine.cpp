// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "layout.h"
#include "zoneengine.h"

#include <QTest>

using namespace SZ;

namespace
{
// Two side-by-side zones with a 10 px gap: [0, 500) and [510, 1000).
const QList<QRectF> s_pair{QRectF(0, 0, 500, 500), QRectF(510, 0, 490, 500)};

QList<QRectF> gridRects(const Layout &layout, double spacing = 0)
{
    Layout copy = layout;
    copy.spacing = int(spacing);
    copy.showSpacing = spacing > 0;
    return copy.zoneRects(QRectF(0, 0, 1200, 900));
}
}

class TestZoneEngine : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void insideOneZone()
    {
        QCOMPARE(zonesFromPoint(s_pair, {250, 100}, 20, OverlapAlgorithm::Smallest), ZoneSet{0});
        QCOMPARE(zonesFromPoint(s_pair, {800, 100}, 20, OverlapAlgorithm::Smallest), ZoneSet{1});
    }

    void boundarySpansBothZones()
    {
        // In the gap, and just inside either zone near the shared edge.
        QCOMPARE(zonesFromPoint(s_pair, {505, 100}, 20, OverlapAlgorithm::Smallest), (ZoneSet{0, 1}));
        QCOMPARE(zonesFromPoint(s_pair, {495, 100}, 20, OverlapAlgorithm::Smallest), (ZoneSet{0, 1}));
        QCOMPARE(zonesFromPoint(s_pair, {515, 100}, 20, OverlapAlgorithm::Smallest), (ZoneSet{0, 1}));
    }

    void farFromBoundaryIsSingleZone()
    {
        QCOMPARE(zonesFromPoint(s_pair, {470, 100}, 20, OverlapAlgorithm::Smallest), ZoneSet{0});
        QCOMPARE(zonesFromPoint(s_pair, {540, 100}, 20, OverlapAlgorithm::Smallest), ZoneSet{1});
    }

    void radiusControlsBand()
    {
        // With a zero radius, the gap is a dead zone and edges never span.
        QCOMPARE(zonesFromPoint(s_pair, {505, 100}, 0, OverlapAlgorithm::Smallest), ZoneSet{});
        QCOMPARE(zonesFromPoint(s_pair, {499, 100}, 0, OverlapAlgorithm::Smallest), ZoneSet{0});
        // A large radius widens the spanning band.
        QCOMPARE(zonesFromPoint(s_pair, {450, 100}, 80, OverlapAlgorithm::Smallest), (ZoneSet{0, 1}));
    }

    void outsideEdgeOfSingleZoneIsNotAHit()
    {
        QCOMPARE(zonesFromPoint(s_pair, {-10, 100}, 20, OverlapAlgorithm::Smallest), ZoneSet{});
        QCOMPARE(zonesFromPoint(s_pair, {250, -5}, 20, OverlapAlgorithm::Smallest), ZoneSet{});
        QCOMPARE(zonesFromPoint(s_pair, {5000, 5000}, 20, OverlapAlgorithm::Smallest), ZoneSet{});
    }

    void cornerOfFourZonesSpansAll()
    {
        const QList<QRectF> rects = gridRects(Templates::grid(4), 10);
        QCOMPARE(rects.size(), 4);
        const QPointF centre(600, 450);
        QCOMPARE(zonesFromPoint(rects, centre, 20, OverlapAlgorithm::Smallest), (ZoneSet{0, 1, 2, 3}));
    }

    void priorityGridBoundary()
    {
        // Default layout: 1:2:1 columns with 16 px spacing on a 1200 px wide work area.
        Layout layout = Templates::priorityGrid(3);
        const QList<QRectF> rects = layout.zoneRects(QRectF(0, 0, 1200, 900));
        const double boundary = (rects[0].right() + rects[1].left()) / 2;
        QCOMPARE(zonesFromPoint(rects, {boundary, 450}, layout.sensitivityRadius, OverlapAlgorithm::Smallest), (ZoneSet{0, 1}));
        QCOMPARE(zonesFromPoint(rects, {150, 450}, layout.sensitivityRadius, OverlapAlgorithm::Smallest), ZoneSet{0});
    }

    void overlappingZonesUseAlgorithm_data()
    {
        QTest::addColumn<int>("algorithm");
        QTest::addColumn<QPointF>("point");
        QTest::addColumn<ZoneSet>("expected");

        // zone 0: big, zone 1: small inside it on the left
        QTest::newRow("smallest") << int(OverlapAlgorithm::Smallest) << QPointF(200, 200) << ZoneSet{1};
        QTest::newRow("largest") << int(OverlapAlgorithm::Largest) << QPointF(200, 200) << ZoneSet{0};
        QTest::newRow("closest centre: near small") << int(OverlapAlgorithm::ClosestCenter) << QPointF(200, 200) << ZoneSet{1};
        QTest::newRow("closest centre: near big") << int(OverlapAlgorithm::ClosestCenter) << QPointF(390, 390) << ZoneSet{0};
        QTest::newRow("positional: left part") << int(OverlapAlgorithm::Positional) << QPointF(110, 200) << ZoneSet{0};
        QTest::newRow("positional: right part") << int(OverlapAlgorithm::Positional) << QPointF(290, 200) << ZoneSet{1};
    }

    void overlappingZonesUseAlgorithm()
    {
        QFETCH(int, algorithm);
        QFETCH(QPointF, point);
        QFETCH(ZoneSet, expected);
        const QList<QRectF> zones{QRectF(0, 0, 800, 800), QRectF(100, 100, 200, 200)};
        QCOMPARE(zonesFromPoint(zones, point, 20, OverlapAlgorithm(algorithm)), expected);
    }

    void combinedRange()
    {
        const QList<QRectF> rects = gridRects(Templates::grid(4), 10);
        QCOMPARE(combinedZoneRange(rects, {0}, {3}), (ZoneSet{0, 1, 2, 3}));
        QCOMPARE(combinedZoneRange(rects, {0}, {1}), (ZoneSet{0, 1}));
        QCOMPARE(combinedZoneRange(rects, {2}, {2}), ZoneSet{2});

        const QList<QRectF> columns = gridRects(Templates::columns(3), 10);
        QCOMPARE(combinedZoneRange(columns, {0}, {2}), (ZoneSet{0, 1, 2}));
    }

    void combinedRectCoversZones()
    {
        QCOMPARE(combinedRect(s_pair, {0, 1}), QRectF(0, 0, 1000, 500));
        QCOMPARE(combinedRect(s_pair, {1}), s_pair[1]);
        QVERIFY(combinedRect(s_pair, {}).isNull());
        QVERIFY(combinedRect(s_pair, {7}).isNull());
    }

    void highlightSelectMany()
    {
        const QList<QRectF> columns = gridRects(Templates::columns(3), 10);
        HighlightState state;
        QVERIFY(state.update(columns, {100, 100}, 20, OverlapAlgorithm::Smallest, true));
        QCOMPARE(state.zones(), ZoneSet{0});
        QVERIFY(state.update(columns, {1100, 100}, 20, OverlapAlgorithm::Smallest, true));
        QCOMPARE(state.zones(), (ZoneSet{0, 1, 2}));
        // Moving back narrows the range again, anchored at the first zone.
        state.update(columns, {600, 100}, 20, OverlapAlgorithm::Smallest, true);
        QCOMPARE(state.zones(), (ZoneSet{0, 1}));
        // Releasing Ctrl drops the anchor.
        state.update(columns, {1100, 100}, 20, OverlapAlgorithm::Smallest, false);
        QCOMPARE(state.zones(), ZoneSet{2});
        QVERIFY(!state.update(columns, {1100, 120}, 20, OverlapAlgorithm::Smallest, false));
        state.reset();
        QVERIFY(state.zones().isEmpty());
    }

    void keyboardByIndex()
    {
        QCOMPARE(zoneByIndex(3, {}, Direction::Right), ZoneSet{0});
        QCOMPARE(zoneByIndex(3, {}, Direction::Left), ZoneSet{2});
        QCOMPARE(zoneByIndex(3, {0}, Direction::Right), ZoneSet{1});
        QCOMPARE(zoneByIndex(3, {2}, Direction::Right), ZoneSet{0});
        QCOMPARE(zoneByIndex(3, {0}, Direction::Left), ZoneSet{2});
        QCOMPARE(zoneByIndex(3, {0, 1}, Direction::Right), ZoneSet{2});
        QCOMPARE(zoneByIndex(0, {}, Direction::Right), ZoneSet{});
    }

    void keyboardByPosition()
    {
        const QList<QRectF> rects = gridRects(Templates::grid(4), 10); // 2x2
        QCOMPARE(zoneInDirection(rects, rects[0], Direction::Right), 1);
        QCOMPARE(zoneInDirection(rects, rects[0], Direction::Down), 2);
        QCOMPARE(zoneInDirection(rects, rects[3], Direction::Up), 1);
        QCOMPARE(zoneInDirection(rects, rects[3], Direction::Left), 2);
        QCOMPARE(zoneInDirection(rects, rects[1], Direction::Right), -1);
        QCOMPARE(zoneInDirection(rects, rects[0], Direction::Up), -1);

        // Zones entirely beyond the source win over overlapping ones.
        QCOMPARE(zoneInDirection(rects, QRectF(0, 500, 100, 100), Direction::Right), 3);
        QCOMPARE(zoneInDirection(rects, QRectF(0, 100, 100, 100), Direction::Right), 1);
        // With nothing entirely beyond, fall back to centres further along.
        QCOMPARE(zoneInDirection(rects, QRectF(700, 500, 400, 100), Direction::Right), -1);
        QCOMPARE(zoneInDirection(rects, QRectF(100, 500, 600, 100), Direction::Right), 3);

        // Priority grid: down from the top-right zone is the bottom-right zone, not the tall middle one.
        const QList<QRectF> priority = gridRects(Templates::priorityGrid(4), 10);
        QCOMPARE(zoneInDirection(priority, priority[2], Direction::Down), 3);
        QCOMPARE(zoneInDirection(priority, priority[3], Direction::Left), 1);
    }

    void keyboardExtend()
    {
        const QList<QRectF> columns = gridRects(Templates::columns(3), 10);
        QCOMPARE(extendInDirection(columns, {0}, Direction::Right), (ZoneSet{0, 1}));
        QCOMPARE(extendInDirection(columns, {0, 1}, Direction::Right), (ZoneSet{0, 1, 2}));
        QCOMPARE(extendInDirection(columns, {0, 1, 2}, Direction::Right), ZoneSet{});
        QCOMPARE(extendInDirection(columns, {2}, Direction::Left), (ZoneSet{1, 2}));

        const QList<QRectF> priority = gridRects(Templates::priorityGrid(4), 10);
        QCOMPARE(extendInDirection(priority, {2}, Direction::Down), (ZoneSet{2, 3}));
        // Zone 1 is full height, so the rectangular range must also take in zone 3.
        QCOMPARE(extendInDirection(priority, {2}, Direction::Left), (ZoneSet{1, 2, 3}));
    }
};

QTEST_GUILESS_MAIN(TestZoneEngine)
#include "tst_zoneengine.moc"
