// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QList>
#include <QPointF>
#include <QRectF>

namespace SZ
{

/// How to choose between zones that genuinely overlap (canvas layouts).
enum class OverlapAlgorithm {
    Smallest,
    Largest,
    Positional,
    ClosestCenter,
};

enum class Direction {
    Left,
    Right,
    Up,
    Down,
};

using ZoneSet = QList<int>; // sorted, unique zone indices

/**
 * Zones under @p point.
 *
 * Every zone whose rectangle grown by @p radius contains the point is captured.
 * Captured zones that only touch (they are neighbours, not overlapping) are all
 * returned, which is what makes a window span two zones when dropped on the
 * boundary between them. Captured zones that really overlap are resolved to a
 * single zone with @p algorithm.
 */
ZoneSet zonesFromPoint(const QList<QRectF> &zones, const QPointF &point, double radius, OverlapAlgorithm algorithm);

/// All zones that lie inside the bounding rectangle of @p initial and @p final.
ZoneSet combinedZoneRange(const QList<QRectF> &zones, const ZoneSet &initial, const ZoneSet &final);

/// Bounding rectangle of the given zones (empty if none are valid).
QRectF combinedRect(const QList<QRectF> &zones, const ZoneSet &set);

/**
 * Highlight state for a drag: tracks the zones under the cursor and, while
 * "select many" is held (Ctrl or middle click), the rectangular range between
 * the zone where the selection started and the current zone.
 */
class HighlightState
{
public:
    /// Returns true when the highlighted set changed.
    bool update(const QList<QRectF> &zones, const QPointF &point, double radius, OverlapAlgorithm algorithm, bool selectMany);
    void reset();
    const ZoneSet &zones() const
    {
        return m_highlighted;
    }

private:
    ZoneSet m_highlighted;
    ZoneSet m_initial;
};

/// Zone index set for keyboard movement by index: left/up = previous, right/down = next, wrapping.
ZoneSet zoneByIndex(int zoneCount, const ZoneSet &current, Direction direction);

/**
 * Nearest zone in @p direction from @p from (a window or zone rectangle), or -1.
 * Zones whose centre is beyond @p from's centre in the given direction qualify;
 * the closest by direction distance, weighted towards zones in line with @p from, wins.
 */
int zoneInDirection(const QList<QRectF> &zones, const QRectF &from, Direction direction);

/// Grow @p current towards @p direction by the next zone, as a rectangular range. Empty if impossible.
ZoneSet extendInDirection(const QList<QRectF> &zones, const ZoneSet &current, Direction direction);

} // namespace SZ
