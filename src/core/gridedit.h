// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "layout.h"

#include <Qt>

namespace SZ::GridEdit
{

/**
 * Editing operations on grid layouts, as in the FancyZones grid editor.
 * Positions are fractions (0..1) of the whole layout along the relevant axis.
 * Qt::Vertical means a vertical line (a column boundary), Qt::Horizontal a row boundary.
 * All operations keep the layout valid and renumber zones in reading order.
 */

/// Split @p zone with a line at @p position. Returns false if the position is outside the zone or too close to its edge.
bool splitZone(Layout &layout, int zone, Qt::Orientation line, double position, double minSize = 0.02);

/// Merge the zones into one. The selection grows to the smallest rectangle of whole zones containing them.
bool mergeZones(Layout &layout, const QList<int> &zones);

/**
 * Remove @p zone by merging it into a neighbour. Prefers the merge that swallows the fewest
 * other zones (normally a neighbour sharing a full edge, which simply grows), then the smaller
 * neighbour, then the lower zone number. Returns false if the layout has only one zone.
 */
bool removeZone(Layout &layout, int zone);

/// Move boundary @p index (between column/row index-1 and index) to @p position, clamped so neither side gets smaller than @p minSize.
bool moveDivider(Layout &layout, Qt::Orientation line, int index, double position, double minSize = 0.02);

/// Renumber zones in reading order and drop rows/columns that no longer separate anything.
void normalise(Layout &layout);

/// A draggable piece of a boundary, for drawing editor handles.
struct Divider {
    Qt::Orientation line;
    int index; // boundary index for moveDivider()
    double position; // along the axis the line crosses
    double start; // extent along the line
    double end;
};

QList<Divider> dividers(const Layout &layout);

/// Boundaries (size+1 values from 0 to 1) of the normalised row or column sizes.
QList<double> edges(const QList<double> &sizes);

} // namespace SZ::GridEdit
