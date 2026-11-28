// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "layout.h"

#include <QJsonArray>

#include <algorithm>
#include <climits>
#include <numeric>

namespace SZ
{

namespace
{

QString typeToString(LayoutType type)
{
    return type == LayoutType::Canvas ? QStringLiteral("canvas") : QStringLiteral("grid");
}

QList<double> cumulative(const QList<double> &sizes)
{
    // Returns size()+1 boundaries in 0..1.
    const double total = std::accumulate(sizes.begin(), sizes.end(), 0.0);
    QList<double> result;
    result.reserve(sizes.size() + 1);
    double running = 0;
    result.append(0);
    for (double size : sizes) {
        running += size;
        result.append(total > 0 ? running / total : 0);
    }
    result.last() = 1.0; // avoid floating point drift at the far edge
    return result;
}

QList<double> equalParts(int count)
{
    return QList<double>(count, 1.0);
}

Layout makeGrid(const QString &id, const QString &name, const QList<double> &rows, const QList<double> &columns, const QList<QList<int>> &cells)
{
    Layout layout;
    layout.id = id;
    layout.name = name;
    layout.type = LayoutType::Grid;
    layout.rows = rows;
    layout.columns = columns;
    layout.cells = cells;
    return layout;
}

QJsonArray toJsonArray(const QList<double> &values)
{
    QJsonArray array;
    for (double value : values) {
        array.append(value);
    }
    return array;
}

bool readDoubles(const QJsonValue &value, QList<double> &out)
{
    if (!value.isArray()) {
        return false;
    }
    out.clear();
    for (const QJsonValue &item : value.toArray()) {
        if (!item.isDouble()) {
            return false;
        }
        out.append(item.toDouble());
    }
    return true;
}

} // namespace

int Layout::zoneCount() const
{
    if (type == LayoutType::Canvas) {
        return zones.size();
    }
    int maxIndex = -1;
    for (const auto &row : cells) {
        for (int index : row) {
            maxIndex = std::max(maxIndex, index);
        }
    }
    return maxIndex + 1;
}

bool Layout::isValid(QString *error) const
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (id.isEmpty()) {
        return fail(QStringLiteral("layout has no id"));
    }
    if (spacing < 0 || sensitivityRadius < 0) {
        return fail(QStringLiteral("spacing and sensitivity radius must not be negative"));
    }

    if (type == LayoutType::Canvas) {
        for (const CanvasZone &zone : zones) {
            if (zone.width <= 0 || zone.height <= 0) {
                return fail(QStringLiteral("canvas zone has no area"));
            }
        }
        return true;
    }

    if (rows.isEmpty() || columns.isEmpty()) {
        return fail(QStringLiteral("grid needs at least one row and one column"));
    }
    for (double value : rows) {
        if (value <= 0) {
            return fail(QStringLiteral("grid row sizes must be positive"));
        }
    }
    for (double value : columns) {
        if (value <= 0) {
            return fail(QStringLiteral("grid column sizes must be positive"));
        }
    }
    if (cells.size() != rows.size()) {
        return fail(QStringLiteral("cell map has the wrong number of rows"));
    }
    for (const auto &row : cells) {
        if (row.size() != columns.size()) {
            return fail(QStringLiteral("cell map has the wrong number of columns"));
        }
    }

    // Every zone index from 0..n-1 must be used, and each must cover exactly
    // its bounding rectangle of cells (merged cells must be rectangular).
    const int count = zoneCount();
    for (int index = 0; index < count; ++index) {
        int minRow = INT_MAX, maxRow = -1, minCol = INT_MAX, maxCol = -1;
        int cellCount = 0;
        for (int r = 0; r < cells.size(); ++r) {
            for (int c = 0; c < cells[r].size(); ++c) {
                if (cells[r][c] == index) {
                    minRow = std::min(minRow, r);
                    maxRow = std::max(maxRow, r);
                    minCol = std::min(minCol, c);
                    maxCol = std::max(maxCol, c);
                    ++cellCount;
                }
            }
        }
        if (cellCount == 0) {
            return fail(QStringLiteral("zone %1 has no cells").arg(index));
        }
        if (cellCount != (maxRow - minRow + 1) * (maxCol - minCol + 1)) {
            return fail(QStringLiteral("zone %1 is not rectangular").arg(index));
        }
    }
    for (const auto &row : cells) {
        for (int index : row) {
            if (index < 0) {
                return fail(QStringLiteral("negative zone index"));
            }
        }
    }
    return true;
}

QList<QRectF> Layout::zoneRects(const QRectF &workArea) const
{
    QList<QRectF> result;
    if (workArea.isEmpty() || !isValid()) {
        return result;
    }

    if (type == LayoutType::Canvas) {
        for (const CanvasZone &zone : zones) {
            result.append(QRectF(workArea.x() + zone.x * workArea.width(),
                                 workArea.y() + zone.y * workArea.height(),
                                 zone.width * workArea.width(),
                                 zone.height * workArea.height()));
        }
        return result;
    }

    const double gap = showSpacing ? spacing : 0;
    const QList<double> rowEdges = cumulative(rows);
    const QList<double> colEdges = cumulative(columns);
    const int rowCount = rows.size();
    const int colCount = columns.size();
    const double innerWidth = std::max(0.0, workArea.width() - gap * (colCount + 1));
    const double innerHeight = std::max(0.0, workArea.height() - gap * (rowCount + 1));

    result.resize(zoneCount());
    for (int r = 0; r < rowCount; ++r) {
        for (int c = 0; c < colCount; ++c) {
            const int index = cells[r][c];
            const bool firstCell = (r == 0 || cells[r - 1][c] != index) && (c == 0 || cells[r][c - 1] != index);
            if (!firstCell) {
                continue;
            }
            int maxRow = r;
            while (maxRow + 1 < rowCount && cells[maxRow + 1][c] == index) {
                ++maxRow;
            }
            int maxCol = c;
            while (maxCol + 1 < colCount && cells[r][maxCol + 1] == index) {
                ++maxCol;
            }

            // Gaps are taken out first and the remaining space is split by the
            // row/column fractions, so equal fractions give equal zones and every
            // gap (edges included) is exactly `spacing`. A merged zone also covers
            // the gaps between the cells it spans.
            const double left = workArea.x() + gap * (c + 1) + colEdges[c] * innerWidth;
            const double right = workArea.x() + gap * (maxCol + 1) + colEdges[maxCol + 1] * innerWidth;
            const double top = workArea.y() + gap * (r + 1) + rowEdges[r] * innerHeight;
            const double bottom = workArea.y() + gap * (maxRow + 1) + rowEdges[maxRow + 1] * innerHeight;

            result[index] = QRectF(QPointF(left, top), QPointF(right, bottom)).normalized();
        }
    }
    return result;
}

QJsonObject Layout::toJson() const
{
    QJsonObject object;
    object[QStringLiteral("id")] = id;
    object[QStringLiteral("name")] = name;
    object[QStringLiteral("type")] = typeToString(type);
    object[QStringLiteral("spacing")] = spacing;
    object[QStringLiteral("showSpacing")] = showSpacing;
    object[QStringLiteral("sensitivityRadius")] = sensitivityRadius;
    if (type == LayoutType::Grid) {
        object[QStringLiteral("rows")] = toJsonArray(rows);
        object[QStringLiteral("columns")] = toJsonArray(columns);
        QJsonArray cellRows;
        for (const auto &row : cells) {
            QJsonArray cellRow;
            for (int index : row) {
                cellRow.append(index);
            }
            cellRows.append(cellRow);
        }
        object[QStringLiteral("cells")] = cellRows;
    } else {
        QJsonArray zoneArray;
        for (const CanvasZone &zone : zones) {
            zoneArray.append(QJsonObject{
                {QStringLiteral("x"), zone.x},
                {QStringLiteral("y"), zone.y},
                {QStringLiteral("width"), zone.width},
                {QStringLiteral("height"), zone.height},
            });
        }
        object[QStringLiteral("zones")] = zoneArray;
    }
    return object;
}

std::optional<Layout> Layout::fromJson(const QJsonObject &object, QString *error)
{
    auto fail = [error](const QString &message) -> std::optional<Layout> {
        if (error) {
            *error = message;
        }
        return std::nullopt;
    };

    Layout layout;
    layout.id = object.value(QStringLiteral("id")).toString();
    layout.name = object.value(QStringLiteral("name")).toString(layout.id);
    const QString type = object.value(QStringLiteral("type")).toString(QStringLiteral("grid"));
    if (type == QLatin1String("grid")) {
        layout.type = LayoutType::Grid;
    } else if (type == QLatin1String("canvas")) {
        layout.type = LayoutType::Canvas;
    } else {
        return fail(QStringLiteral("unknown layout type '%1'").arg(type));
    }
    layout.spacing = object.value(QStringLiteral("spacing")).toInt(layout.spacing);
    layout.showSpacing = object.value(QStringLiteral("showSpacing")).toBool(layout.showSpacing);
    layout.sensitivityRadius = object.value(QStringLiteral("sensitivityRadius")).toInt(layout.sensitivityRadius);

    if (layout.type == LayoutType::Grid) {
        if (!readDoubles(object.value(QStringLiteral("rows")), layout.rows) || !readDoubles(object.value(QStringLiteral("columns")), layout.columns)) {
            return fail(QStringLiteral("grid layout '%1' needs numeric rows and columns").arg(layout.id));
        }
        const QJsonValue cellsValue = object.value(QStringLiteral("cells"));
        if (cellsValue.isArray()) {
            for (const QJsonValue &rowValue : cellsValue.toArray()) {
                QList<int> row;
                for (const QJsonValue &cell : rowValue.toArray()) {
                    row.append(cell.toInt(-1));
                }
                layout.cells.append(row);
            }
        } else {
            // No cell map: one zone per cell, numbered row by row.
            int index = 0;
            for (int r = 0; r < layout.rows.size(); ++r) {
                QList<int> row;
                for (int c = 0; c < layout.columns.size(); ++c) {
                    row.append(index++);
                }
                layout.cells.append(row);
            }
        }
    } else {
        for (const QJsonValue &zoneValue : object.value(QStringLiteral("zones")).toArray()) {
            const QJsonObject zone = zoneValue.toObject();
            layout.zones.append(CanvasZone{
                zone.value(QStringLiteral("x")).toDouble(),
                zone.value(QStringLiteral("y")).toDouble(),
                zone.value(QStringLiteral("width")).toDouble(),
                zone.value(QStringLiteral("height")).toDouble(),
            });
        }
    }

    QString validationError;
    if (!layout.isValid(&validationError)) {
        return fail(QStringLiteral("layout '%1': %2").arg(layout.id, validationError));
    }
    return layout;
}

namespace Templates
{

Layout columns(int count)
{
    count = std::max(1, count);
    QList<int> row(count);
    std::iota(row.begin(), row.end(), 0);
    return makeGrid(QStringLiteral("columns-%1").arg(count), QStringLiteral("Columns (%1)").arg(count), {1.0}, equalParts(count), {row});
}

Layout rows(int count)
{
    count = std::max(1, count);
    QList<QList<int>> cells;
    for (int i = 0; i < count; ++i) {
        cells.append(QList<int>{i});
    }
    return makeGrid(QStringLiteral("rows-%1").arg(count), QStringLiteral("Rows (%1)").arg(count), equalParts(count), {1.0}, cells);
}

Layout grid(int count)
{
    count = std::max(1, count);
    // Same row/column choice as FancyZones: the largest r with count / r >= r.
    int rowCount = 1;
    while (count / rowCount >= rowCount) {
        ++rowCount;
    }
    --rowCount;
    int colCount = count / rowCount + (count % rowCount == 0 ? 0 : 1);

    QList<QList<int>> cells;
    int index = 0;
    for (int r = 0; r < rowCount; ++r) {
        QList<int> row;
        for (int c = 0; c < colCount; ++c) {
            row.append(index++);
            if (index == count) {
                --index; // the last zone absorbs any remaining cells
            }
        }
        cells.append(row);
    }
    return makeGrid(QStringLiteral("grid-%1").arg(count), QStringLiteral("Grid (%1)").arg(count), equalParts(rowCount), equalParts(colCount), cells);
}

Layout priorityGrid(int count)
{
    count = std::max(1, count);
    const QList<double> r1{1.0};
    const QList<double> r2{1.0, 1.0};
    const QList<double> r3{1.0, 1.0, 1.0};
    const QList<double> c3{1.0, 2.0, 1.0};
    const QList<double> c4{1.0, 1.0, 1.0, 1.0};

    Layout layout;
    switch (count) {
    case 1:
        layout = makeGrid({}, {}, r1, {1.0}, {{0}});
        break;
    case 2:
        layout = makeGrid({}, {}, r1, {2.0, 1.0}, {{0, 1}});
        break;
    case 3:
        layout = makeGrid({}, {}, r1, c3, {{0, 1, 2}});
        break;
    case 4:
        layout = makeGrid({}, {}, r2, c3, {{0, 1, 2}, {0, 1, 3}});
        break;
    case 5:
        layout = makeGrid({}, {}, r2, c3, {{0, 1, 2}, {3, 1, 4}});
        break;
    case 6:
        layout = makeGrid({}, {}, r3, c3, {{0, 1, 2}, {0, 1, 3}, {4, 1, 5}});
        break;
    case 7:
        layout = makeGrid({}, {}, r3, c3, {{0, 1, 2}, {3, 1, 4}, {5, 1, 6}});
        break;
    case 8:
        layout = makeGrid({}, {}, r3, c4, {{0, 1, 2, 3}, {4, 1, 2, 5}, {6, 1, 2, 7}});
        break;
    case 9:
        layout = makeGrid({}, {}, r3, c4, {{0, 1, 2, 3}, {4, 1, 2, 5}, {6, 1, 7, 8}});
        break;
    case 10:
        layout = makeGrid({}, {}, r3, c4, {{0, 1, 2, 3}, {4, 1, 5, 6}, {7, 1, 8, 9}});
        break;
    case 11:
        layout = makeGrid({}, {}, r3, c4, {{0, 1, 2, 3}, {4, 1, 5, 6}, {7, 8, 9, 10}});
        break;
    default:
        layout = grid(count);
        break;
    }
    layout.id = QStringLiteral("priority-grid-%1").arg(count);
    layout.name = QStringLiteral("Priority Grid (%1)").arg(count);
    return layout;
}

Layout focus(int count)
{
    count = std::max(1, count);
    Layout layout;
    layout.id = QStringLiteral("focus-%1").arg(count);
    layout.name = QStringLiteral("Focus (%1)").arg(count);
    layout.type = LayoutType::Canvas;
    const double step = count <= 1 ? 0 : 0.03;
    for (int i = 0; i < count; ++i) {
        layout.zones.append(CanvasZone{0.05 + i * step, 0.05 + i * step, 0.4, 0.4});
    }
    return layout;
}

Layout blank()
{
    Layout layout;
    layout.id = QStringLiteral("blank");
    layout.name = QStringLiteral("No layout");
    layout.type = LayoutType::Canvas;
    return layout;
}

Layout evenGrid(int rowCount, int columnCount)
{
    rowCount = std::max(1, rowCount);
    columnCount = std::max(1, columnCount);
    QList<QList<int>> cells;
    for (int r = 0; r < rowCount; ++r) {
        QList<int> row;
        for (int c = 0; c < columnCount; ++c) {
            row.append(r * columnCount + c);
        }
        cells.append(row);
    }
    return makeGrid(QStringLiteral("grid-%1x%2").arg(rowCount).arg(columnCount),
                    QStringLiteral("Grid (%1 × %2)").arg(rowCount).arg(columnCount),
                    equalParts(rowCount), equalParts(columnCount), cells);
}

Layout horizontal()
{
    Layout layout = evenGrid(2, 3);
    layout.name = QStringLiteral("Horizontal (2 × 3)");
    return layout;
}

Layout vertical()
{
    Layout layout = evenGrid(3, 2);
    layout.name = QStringLiteral("Vertical (3 × 2)");
    return layout;
}

QList<Layout> defaults()
{
    return {
        horizontal(),
        vertical(),
        priorityGrid(3),
        columns(3),
        rows(3),
        grid(4),
        focus(3),
        blank(),
    };
}

} // namespace Templates

} // namespace SZ
