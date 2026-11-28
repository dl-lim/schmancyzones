// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "zoneengine.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace SZ
{

namespace
{

constexpr double s_overlappingCentresSensitivity = 75; // squared pixels, as in FancyZones
constexpr double s_epsilon = 0.5;

double area(const QRectF &rect)
{
    return rect.width() * rect.height();
}

bool containsInclusive(const QRectF &outer, const QRectF &inner)
{
    return outer.left() - s_epsilon <= inner.left() && inner.right() <= outer.right() + s_epsilon
        && outer.top() - s_epsilon <= inner.top() && inner.bottom() <= outer.bottom() + s_epsilon;
}

template<typename Compare>
ZoneSet selectPriority(const QList<QRectF> &zones, const ZoneSet &captured, Compare better)
{
    int chosen = 0;
    for (int i = 1; i < captured.size(); ++i) {
        if (better(zones[captured[i]], zones[captured[chosen]])) {
            chosen = i;
        }
    }
    return {captured[chosen]};
}

ZoneSet selectSubregion(const QList<QRectF> &zones, const ZoneSet &captured, const QPointF &point, double radius)
{
    auto expanded = [radius](QRectF rect) {
        return rect.adjusted(-radius / 2, -radius / 2, radius / 2, radius / 2);
    };
    QRectF overlap = expanded(zones[captured[0]]);
    for (int i = 1; i < captured.size(); ++i) {
        overlap = overlap.intersected(expanded(zones[captured[i]]));
    }
    const double width = std::max(overlap.width(), 1.0);
    const double height = std::max(overlap.height(), 1.0);
    const int count = captured.size();
    int index;
    if (height > width) {
        index = int(std::floor((point.y() - overlap.top()) * count / height));
    } else {
        index = int(std::floor((point.x() - overlap.left()) * count / width));
    }
    index = std::clamp(index, 0, count - 1);
    return {captured[index]};
}

double squaredDistance(const QPointF &a, const QPointF &b)
{
    const QPointF d = a - b;
    return d.x() * d.x() + d.y() * d.y();
}

} // namespace

ZoneSet zonesFromPoint(const QList<QRectF> &zones, const QPointF &point, double radius, OverlapAlgorithm algorithm)
{
    ZoneSet captured;
    int strictlyCaptured = 0;
    for (int i = 0; i < zones.size(); ++i) {
        const QRectF &zone = zones[i];
        if (zone.isEmpty()) {
            continue;
        }
        if (zone.left() - radius <= point.x() && point.x() <= zone.right() + radius
            && zone.top() - radius <= point.y() && point.y() <= zone.bottom() + radius) {
            captured.append(i);
        }
        if (zone.left() <= point.x() && point.x() < zone.right() && zone.top() <= point.y() && point.y() < zone.bottom()) {
            ++strictlyCaptured;
        }
    }

    // Only near the outside edge of a single zone: not a hit.
    if (captured.size() == 1 && strictlyCaptured == 0) {
        return {};
    }

    bool overlap = false;
    for (int i = 0; i < captured.size() && !overlap; ++i) {
        for (int j = i + 1; j < captured.size(); ++j) {
            const QRectF &a = zones[captured[i]];
            const QRectF &b = zones[captured[j]];
            if (std::max(a.top(), b.top()) + radius < std::min(a.bottom(), b.bottom())
                && std::max(a.left(), b.left()) + radius < std::min(a.right(), b.right())) {
                overlap = true;
                break;
            }
        }
    }

    if (!overlap) {
        return captured; // neighbours (or a single zone): span all of them
    }

    switch (algorithm) {
    case OverlapAlgorithm::Smallest:
        return selectPriority(zones, captured, [](const QRectF &a, const QRectF &b) {
            return area(a) < area(b);
        });
    case OverlapAlgorithm::Largest:
        return selectPriority(zones, captured, [](const QRectF &a, const QRectF &b) {
            return area(a) > area(b);
        });
    case OverlapAlgorithm::Positional:
        return selectSubregion(zones, captured, point, radius);
    case OverlapAlgorithm::ClosestCenter:
        return selectPriority(zones, captured, [&point](const QRectF &a, const QRectF &b) {
            if (squaredDistance(a.center(), b.center()) > s_overlappingCentresSensitivity) {
                return squaredDistance(a.center(), point) < squaredDistance(b.center(), point);
            }
            return area(a) < area(b);
        });
    }
    return {captured.first()};
}

QRectF combinedRect(const QList<QRectF> &zones, const ZoneSet &set)
{
    QRectF result;
    bool empty = true;
    for (int index : set) {
        if (index < 0 || index >= zones.size()) {
            continue;
        }
        result = empty ? zones[index] : result.united(zones[index]);
        empty = false;
    }
    return result;
}

ZoneSet combinedZoneRange(const QList<QRectF> &zones, const ZoneSet &initial, const ZoneSet &final)
{
    ZoneSet combined = initial;
    for (int index : final) {
        if (!combined.contains(index)) {
            combined.append(index);
        }
    }
    const QRectF bounds = combinedRect(zones, combined);
    ZoneSet result;
    if (bounds.isNull()) {
        return result;
    }
    for (int i = 0; i < zones.size(); ++i) {
        if (!zones[i].isEmpty() && containsInclusive(bounds, zones[i])) {
            result.append(i);
        }
    }
    return result;
}

bool HighlightState::update(const QList<QRectF> &zones, const QPointF &point, double radius, OverlapAlgorithm algorithm, bool selectMany)
{
    ZoneSet highlighted = zonesFromPoint(zones, point, radius, algorithm);
    if (selectMany) {
        if (m_initial.isEmpty()) {
            m_initial = highlighted;
        } else {
            highlighted = combinedZoneRange(zones, m_initial, highlighted);
        }
    } else {
        m_initial.clear();
    }
    const bool changed = highlighted != m_highlighted;
    m_highlighted = highlighted;
    return changed;
}

void HighlightState::reset()
{
    m_highlighted.clear();
    m_initial.clear();
}

ZoneSet zoneByIndex(int zoneCount, const ZoneSet &current, Direction direction)
{
    if (zoneCount <= 0) {
        return {};
    }
    const bool forward = direction == Direction::Right || direction == Direction::Down;
    if (current.isEmpty()) {
        return {forward ? 0 : zoneCount - 1};
    }
    const int low = *std::min_element(current.begin(), current.end());
    const int high = *std::max_element(current.begin(), current.end());
    return {forward ? (high + 1) % zoneCount : (low - 1 + zoneCount) % zoneCount};
}

int zoneInDirection(const QList<QRectF> &zones, const QRectF &from, Direction direction)
{
    const QPointF origin = from.center();
    const bool horizontal = direction == Direction::Left || direction == Direction::Right;

    // Two passes: first only zones lying entirely beyond @p from in that direction
    // (edge-to-edge distance), then, if there are none, any zone whose centre is
    // further along (centre distance).
    for (int pass = 0; pass < 2; ++pass) {
        int best = -1;
        double bestScore = std::numeric_limits<double>::max();
        for (int i = 0; i < zones.size(); ++i) {
            const QRectF &zone = zones[i];
            if (zone.isEmpty() || containsInclusive(from, zone)) {
                continue;
            }
            const QPointF centre = zone.center();
            double edgeDistance = 0;
            double centreDistance = 0;
            switch (direction) {
            case Direction::Left:
                edgeDistance = from.left() - zone.right();
                centreDistance = origin.x() - centre.x();
                break;
            case Direction::Right:
                edgeDistance = zone.left() - from.right();
                centreDistance = centre.x() - origin.x();
                break;
            case Direction::Up:
                edgeDistance = from.top() - zone.bottom();
                centreDistance = origin.y() - centre.y();
                break;
            case Direction::Down:
                edgeDistance = zone.top() - from.bottom();
                centreDistance = centre.y() - origin.y();
                break;
            }
            double primary;
            if (pass == 0) {
                if (edgeDistance < -s_epsilon) {
                    continue;
                }
                primary = std::max(0.0, edgeDistance);
            } else {
                if (centreDistance <= s_epsilon) {
                    continue;
                }
                primary = centreDistance;
            }
            const double perpendicular = horizontal ? std::max({0.0, zone.top() - from.bottom(), from.top() - zone.bottom()})
                                                    : std::max({0.0, zone.left() - from.right(), from.left() - zone.right()});
            const double offAxis = horizontal ? std::abs(centre.y() - origin.y()) : std::abs(centre.x() - origin.x());
            // Prefer zones in line with the source; break ties towards the closest centre line.
            const double score = primary + 4 * perpendicular + 0.01 * offAxis;
            if (score < bestScore) {
                bestScore = score;
                best = i;
            }
        }
        if (best >= 0) {
            return best;
        }
    }
    return -1;
}

ZoneSet extendInDirection(const QList<QRectF> &zones, const ZoneSet &current, Direction direction)
{
    if (current.isEmpty()) {
        return {};
    }
    const int target = zoneInDirection(zones, combinedRect(zones, current), direction);
    if (target < 0) {
        return {};
    }
    return combinedZoneRange(zones, current, {target});
}

} // namespace SZ
