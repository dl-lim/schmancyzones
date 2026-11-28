// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gridedit.h"

#include <QHash>

#include <algorithm>
#include <climits>
#include <cmath>
#include <numeric>
#include <optional>

namespace SZ::GridEdit
{

namespace
{

constexpr double s_tolerance = 1e-6;

QList<double> normalised(const QList<double> &sizes)
{
    const double total = std::accumulate(sizes.begin(), sizes.end(), 0.0);
    QList<double> result;
    for (double size : sizes) {
        result.append(total > 0 ? size / total : 1.0 / sizes.size());
    }
    return result;
}

void transpose(Layout &layout)
{
    std::swap(layout.rows, layout.columns);
    QList<QList<int>> cells;
    const int rowCount = layout.cells.size();
    const int colCount = rowCount ? layout.cells.first().size() : 0;
    for (int c = 0; c < colCount; ++c) {
        QList<int> row;
        for (int r = 0; r < rowCount; ++r) {
            row.append(layout.cells[r][c]);
        }
        cells.append(row);
    }
    layout.cells = cells;
}

struct CellRect {
    int minRow = INT_MAX;
    int maxRow = -1;
    int minCol = INT_MAX;
    int maxCol = -1;
};

CellRect cellsOf(const Layout &layout, int zone)
{
    CellRect rect;
    for (int r = 0; r < layout.cells.size(); ++r) {
        for (int c = 0; c < layout.cells[r].size(); ++c) {
            if (layout.cells[r][c] == zone) {
                rect.minRow = std::min(rect.minRow, r);
                rect.maxRow = std::max(rect.maxRow, r);
                rect.minCol = std::min(rect.minCol, c);
                rect.maxCol = std::max(rect.maxCol, c);
            }
        }
    }
    return rect;
}

/// Vertical split (a new column boundary); horizontal splits transpose first.
bool splitVertical(Layout &layout, int zone, double position, double minSize)
{
    const CellRect rect = cellsOf(layout, zone);
    if (rect.maxCol < 0) {
        return false;
    }
    layout.columns = normalised(layout.columns);
    QList<double> e = edges(layout.columns);
    const double left = e[rect.minCol];
    const double right = e[rect.maxCol + 1];
    if (position < left + minSize - s_tolerance || position > right - minSize + s_tolerance) {
        return false;
    }

    int firstNewCol = -1;
    for (int k = rect.minCol + 1; k <= rect.maxCol; ++k) {
        if (std::abs(e[k] - position) < 1e-4) {
            firstNewCol = k; // reuse an existing boundary
            break;
        }
    }
    int maxCol = rect.maxCol;
    if (firstNewCol < 0) {
        int c = rect.minCol;
        while (c < rect.maxCol && e[c + 1] <= position) {
            ++c;
        }
        const double width = layout.columns[c];
        const double leftPart = position - e[c];
        if (leftPart < minSize - s_tolerance || width - leftPart < minSize - s_tolerance) {
            return false; // would create a sliver next to an existing boundary
        }
        layout.columns[c] = leftPart;
        layout.columns.insert(c + 1, width - leftPart);
        for (auto &row : layout.cells) {
            row.insert(c + 1, row[c]); // merged cells stay merged across the new column
        }
        firstNewCol = c + 1;
        ++maxCol;
    }

    const int newZone = layout.zoneCount();
    for (int r = rect.minRow; r <= rect.maxRow; ++r) {
        for (int c = firstNewCol; c <= maxCol; ++c) {
            layout.cells[r][c] = newZone;
        }
    }
    normalise(layout);
    return true;
}

bool moveDividerVertical(Layout &layout, int index, double position, double minSize)
{
    if (index <= 0 || index >= layout.columns.size()) {
        return false;
    }
    layout.columns = normalised(layout.columns);
    const QList<double> e = edges(layout.columns);
    const double low = e[index - 1] + minSize;
    const double high = e[index + 1] - minSize;
    if (low > high) {
        return false;
    }
    position = std::clamp(position, low, high);
    layout.columns[index - 1] = position - e[index - 1];
    layout.columns[index] = e[index + 1] - position;
    return true;
}

} // namespace

QList<double> edges(const QList<double> &sizes)
{
    const QList<double> parts = normalised(sizes);
    QList<double> result{0.0};
    double running = 0;
    for (double part : parts) {
        running += part;
        result.append(running);
    }
    result.last() = 1.0;
    return result;
}

void normalise(Layout &layout)
{
    if (layout.type != LayoutType::Grid || layout.cells.isEmpty()) {
        return;
    }
    // Drop columns that are identical to their left neighbour (no boundary left between them).
    for (int c = layout.columns.size() - 1; c > 0; --c) {
        const bool same = std::all_of(layout.cells.begin(), layout.cells.end(), [c](const QList<int> &row) {
            return row[c] == row[c - 1];
        });
        if (same) {
            layout.columns[c - 1] += layout.columns[c];
            layout.columns.removeAt(c);
            for (auto &row : layout.cells) {
                row.removeAt(c);
            }
        }
    }
    for (int r = layout.rows.size() - 1; r > 0; --r) {
        if (layout.cells[r] == layout.cells[r - 1]) {
            layout.rows[r - 1] += layout.rows[r];
            layout.rows.removeAt(r);
            layout.cells.removeAt(r);
        }
    }
    layout.rows = normalised(layout.rows);
    layout.columns = normalised(layout.columns);

    QHash<int, int> mapping;
    for (auto &row : layout.cells) {
        for (int &cell : row) {
            auto it = mapping.find(cell);
            if (it == mapping.end()) {
                it = mapping.insert(cell, mapping.size());
            }
            cell = *it;
        }
    }
}

bool splitZone(Layout &layout, int zone, Qt::Orientation line, double position, double minSize)
{
    if (layout.type != LayoutType::Grid || zone < 0 || zone >= layout.zoneCount()) {
        return false;
    }
    if (line == Qt::Vertical) {
        return splitVertical(layout, zone, position, minSize);
    }
    Layout transposed = layout;
    transpose(transposed);
    if (!splitVertical(transposed, zone, position, minSize)) {
        return false;
    }
    transpose(transposed);
    normalise(transposed); // reading order differs after transposing back
    layout = transposed;
    return true;
}

bool mergeZones(Layout &layout, const QList<int> &zones)
{
    if (layout.type != LayoutType::Grid || zones.size() < 2) {
        return false;
    }
    QList<int> selection = zones;
    CellRect bounds;
    bool grew = true;
    while (grew) {
        bounds = CellRect{};
        for (int zone : std::as_const(selection)) {
            const CellRect rect = cellsOf(layout, zone);
            if (rect.maxCol < 0) {
                return false;
            }
            bounds.minRow = std::min(bounds.minRow, rect.minRow);
            bounds.maxRow = std::max(bounds.maxRow, rect.maxRow);
            bounds.minCol = std::min(bounds.minCol, rect.minCol);
            bounds.maxCol = std::max(bounds.maxCol, rect.maxCol);
        }
        grew = false;
        for (int r = bounds.minRow; r <= bounds.maxRow; ++r) {
            for (int c = bounds.minCol; c <= bounds.maxCol; ++c) {
                if (!selection.contains(layout.cells[r][c])) {
                    selection.append(layout.cells[r][c]);
                    grew = true;
                }
            }
        }
    }
    const int target = *std::min_element(selection.begin(), selection.end());
    for (int r = bounds.minRow; r <= bounds.maxRow; ++r) {
        for (int c = bounds.minCol; c <= bounds.maxCol; ++c) {
            layout.cells[r][c] = target;
        }
    }
    normalise(layout);
    return true;
}

bool removeZone(Layout &layout, int zone)
{
    if (layout.type != LayoutType::Grid || zone < 0 || zone >= layout.zoneCount() || layout.zoneCount() < 2) {
        return false;
    }

    // Zones touching @p zone along an edge.
    QList<int> neighbours;
    const int rowCount = layout.cells.size();
    for (int r = 0; r < rowCount; ++r) {
        const int colCount = layout.cells[r].size();
        for (int c = 0; c < colCount; ++c) {
            if (layout.cells[r][c] != zone) {
                continue;
            }
            const int around[4][2] = {{r - 1, c}, {r + 1, c}, {r, c - 1}, {r, c + 1}};
            for (const auto &cell : around) {
                if (cell[0] < 0 || cell[0] >= rowCount || cell[1] < 0 || cell[1] >= colCount) {
                    continue;
                }
                const int other = layout.cells[cell[0]][cell[1]];
                if (other != zone && !neighbours.contains(other)) {
                    neighbours.append(other);
                }
            }
        }
    }

    Layout unspaced = layout; // areas as fractions of the screen, ignoring gaps
    unspaced.showSpacing = false;
    const QList<QRectF> rects = unspaced.zoneRects(QRectF(0, 0, 1, 1));
    std::optional<Layout> best;
    int bestCount = -1;
    double bestArea = 0;
    int bestNeighbour = INT_MAX;
    for (int neighbour : std::as_const(neighbours)) {
        Layout candidate = layout;
        if (!mergeZones(candidate, {zone, neighbour})) {
            continue;
        }
        const int count = candidate.zoneCount(); // higher = fewer zones swallowed
        const double area = rects.value(neighbour).width() * rects.value(neighbour).height();
        const bool better = count > bestCount
            || (count == bestCount && area < bestArea - 1e-9)
            || (count == bestCount && std::abs(area - bestArea) <= 1e-9 && neighbour < bestNeighbour);
        if (better) {
            best = candidate;
            bestCount = count;
            bestArea = area;
            bestNeighbour = neighbour;
        }
    }
    if (!best) {
        return false;
    }
    layout = *best;
    return true;
}

bool moveDivider(Layout &layout, Qt::Orientation line, int index, double position, double minSize)
{
    if (layout.type != LayoutType::Grid) {
        return false;
    }
    if (line == Qt::Vertical) {
        return moveDividerVertical(layout, index, position, minSize);
    }
    Layout transposed = layout;
    transpose(transposed);
    if (!moveDividerVertical(transposed, index, position, minSize)) {
        return false;
    }
    transpose(transposed);
    layout.rows = transposed.rows;
    return true;
}

QList<Divider> dividers(const Layout &layout)
{
    QList<Divider> result;
    if (layout.type != LayoutType::Grid || !layout.isValid()) {
        return result;
    }
    const QList<double> rowEdges = edges(layout.rows);
    const QList<double> colEdges = edges(layout.columns);
    const int rowCount = layout.rows.size();
    const int colCount = layout.columns.size();

    for (int k = 1; k < colCount; ++k) {
        int r = 0;
        while (r < rowCount) {
            if (layout.cells[r][k - 1] == layout.cells[r][k]) {
                ++r;
                continue;
            }
            int end = r;
            while (end + 1 < rowCount && layout.cells[end + 1][k - 1] != layout.cells[end + 1][k]) {
                ++end;
            }
            result.append(Divider{Qt::Vertical, k, colEdges[k], rowEdges[r], rowEdges[end + 1]});
            r = end + 1;
        }
    }
    for (int k = 1; k < rowCount; ++k) {
        int c = 0;
        while (c < colCount) {
            if (layout.cells[k - 1][c] == layout.cells[k][c]) {
                ++c;
                continue;
            }
            int end = c;
            while (end + 1 < colCount && layout.cells[k - 1][end + 1] != layout.cells[k][end + 1]) {
                ++end;
            }
            result.append(Divider{Qt::Horizontal, k, rowEdges[k], colEdges[c], colEdges[end + 1]});
            c = end + 1;
        }
    }
    return result;
}

} // namespace SZ::GridEdit
