// SPDX-FileCopyrightText: 2026 schmancyzones contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QString>

#include <optional>

namespace SZ
{

enum class LayoutType {
    Grid, // rows/columns with merged cells; zones never overlap
    Canvas, // free rectangles; zones may overlap
};

struct CanvasZone {
    // All values are fractions (0..1) of the work area.
    double x = 0;
    double y = 0;
    double width = 1;
    double height = 1;

    bool operator==(const CanvasZone &other) const = default;
};

/**
 * A zone layout. Geometry is stored resolution-independently: grid row/column
 * sizes and canvas zones are fractions of the work area they are applied to.
 */
struct Layout {
    QString id;
    QString name;
    LayoutType type = LayoutType::Grid;

    // Grid layouts
    QList<double> rows; // relative heights, normalised when used
    QList<double> columns; // relative widths, normalised when used
    QList<QList<int>> cells; // rows x columns, zone index of each cell

    // Canvas layouts
    QList<CanvasZone> zones;

    int spacing = 16; // pixels between zones and around the edges (grid only)
    bool showSpacing = true;
    int sensitivityRadius = 20; // pixels; how close to a boundary counts as "between zones"

    int zoneCount() const;
    bool isValid(QString *error = nullptr) const;

    /// Zone rectangles in the same coordinate space as @p workArea, indexed by zone index.
    QList<QRectF> zoneRects(const QRectF &workArea) const;

    QJsonObject toJson() const;
    static std::optional<Layout> fromJson(const QJsonObject &object, QString *error = nullptr);

    bool operator==(const Layout &other) const = default;
};

/// Built-in templates mirroring the FancyZones presets.
namespace Templates
{
Layout columns(int count);
Layout rows(int count);
Layout grid(int count);
Layout priorityGrid(int count);
Layout focus(int count);
Layout blank();
/// Even grid with @p rowCount rows and @p columnCount columns, one zone per cell.
Layout evenGrid(int rowCount, int columnCount);
/// Default for landscape monitors: 2 rows x 3 columns.
Layout horizontal();
/// Default for portrait monitors: 3 rows x 2 columns.
Layout vertical();
/// All presets with their default zone counts, used to seed a fresh configuration.
QList<Layout> defaults();
}

} // namespace SZ
