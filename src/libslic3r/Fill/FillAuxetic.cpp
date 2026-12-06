// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "FillAuxetic.hpp"

#include "libslic3r/ClipperUtils.hpp"
#include "libslic3r/BoundingBox.hpp"
#include "libslic3r/ExPolygon.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/Polyline.hpp"
#include "libslic3r/libslic3r.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Slic3r {

namespace {

constexpr double kAngle = 30. * PI / 180.; // inclined strut angle from horizontal

// Line length per cell (2a wide, 2H tall) and cell area, for a = 1.
double length_per_unit() { return 4. / std::cos(kAngle) + 2. * (2. / std::cos(kAngle)); }
double area_per_unit()
{
    const double b = std::tan(kAngle);
    const double H = 2. / std::cos(kAngle) - b;
    return 4. * H;
}

coord_t floor_to(coord_t v, coord_t step) { return coord_t(std::floor(double(v) / double(step))) * step; }

} // namespace

AuxeticCell auxetic_cell(double line_spacing, double density)
{
    density = std::clamp(density, 0.01, 1.);
    AuxeticCell c;
    // density = L w / A with L = a * length_per_unit, A = a^2 * area_per_unit.
    c.a = length_per_unit() * line_spacing / (density * area_per_unit());
    c.b = c.a * std::tan(kAngle);
    c.H = c.a * (2. / std::cos(kAngle)) - c.b;
    return c;
}

double auxetic_density(const AuxeticCell &cell, double line_spacing)
{
    const double l = std::hypot(cell.a, cell.b);
    const double h = cell.H + cell.b;
    return (4. * l + 2. * h) * line_spacing / (4. * cell.a * cell.H);
}

Polylines auxetic_pattern(const AuxeticCell &cell, const Point &min, const Point &max)
{
    const coord_t a = scaled<coord_t>(cell.a), b = scaled<coord_t>(cell.b), H = scaled<coord_t>(cell.H);
    Polylines out;
    if (a <= 0 || H <= b)
        return out;
    // Aligned to the world grid so that every layer lines up.
    const coord_t x0 = floor_to(min.x(), 2 * a), y0 = floor_to(min.y(), 2 * H);
    for (coord_t y = y0; y <= max.y(); y += 2 * H) {
        Polyline lower, upper;
        size_t   i = 0;
        for (coord_t x = x0; x <= max.x() + a; x += a, ++i) {
            const bool odd = (i % 2) == 1;
            // Lower row peaks at odd x, upper row dips there: each cell is a bow-tie pointing inward.
            lower.points.emplace_back(x, y + (odd ? b : 0));
            upper.points.emplace_back(x, y + H + (odd ? 0 : b));
            // Vertical walls join the rows where they are furthest apart.
            if (! odd)
                out.push_back(Polyline(Point(x, y), Point(x, y + H + b)));
            else
                out.push_back(Polyline(Point(x, y + H), Point(x, y + 2 * H + b)));
        }
        out.push_back(std::move(lower));
        out.push_back(std::move(upper));
    }
    return out;
}

void FillAuxetic::_fill_surface_single(const FillParams &params, unsigned int /*thickness_layers*/, const std::pair<float, Point> &direction,
                                       ExPolygon expolygon, Polylines &polylines_out)
{
    const AuxeticCell cell = auxetic_cell(this->spacing * std::max(1, int(params.multiline)), params.density);

    // Work in the pattern's frame, rotated by the infill direction about the origin.
    expolygon.rotate(-direction.first);
    const BoundingBox bb = expolygon.contour.bounding_box();
    Polylines lines = auxetic_pattern(cell, bb.min, bb.max);
    for (Polyline &pl : lines)
        pl.rotate(direction.first);
    expolygon.rotate(direction.first);

    multiline_fill(lines, params, spacing);
    lines = intersection_pl(std::move(lines), expolygon);
    chain_or_connect_infill(std::move(lines), expolygon, polylines_out, this->spacing, params);
}

} // namespace Slic3r
