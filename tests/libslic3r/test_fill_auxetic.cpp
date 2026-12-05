// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "libslic3r/ClipperUtils.hpp"
#include "libslic3r/ExPolygon.hpp"
#include "libslic3r/Fill/FillAuxetic.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/Polygon.hpp"
#include "libslic3r/Polyline.hpp"
#include "libslic3r/libslic3r.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>

using namespace Slic3r;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE("The auxetic cell is sized for the requested density", "[FillAuxetic]")
{
    const double density = GENERATE(0.1, 0.2, 0.35, 0.6);
    const double spacing = 0.45;
    const AuxeticCell cell = auxetic_cell(spacing, density);
    CHECK_THAT(auxetic_density(cell, spacing), WithinRel(density, 1e-9));
    // Re-entrant: the rows are further apart than their zig-zag is tall, so the cells stay open.
    CHECK(cell.H > cell.b);
    CHECK_THAT(std::atan2(cell.b, cell.a) * 180. / PI, WithinAbs(30., 1e-9));
}

TEST_CASE("Auxetic cells are bow-ties: each row points into the cell above or below it", "[FillAuxetic]")
{
    AuxeticCell cell;
    cell.a = 2.;
    cell.b = 2. * std::tan(30. * PI / 180.);
    cell.H = 2. * 2. / std::cos(30. * PI / 180.) - cell.b;
    const Polylines lines = auxetic_pattern(cell, Point(0, 0), Point(scaled(8.), scaled(8.)));

    const coord_t b = scaled<coord_t>(cell.b), H = scaled<coord_t>(cell.H);
    size_t rows = 0, walls = 0;
    for (const Polyline &pl : lines) {
        if (pl.points.size() == 2 && pl.points[0].x() == pl.points[1].x()) {
            // A wall joins two rows where they are furthest apart: H + b long.
            ++walls;
            CHECK(std::abs(std::abs(pl.points[1].y() - pl.points[0].y()) - (H + b)) <= 2);
            continue;
        }
        ++rows;
        // Rows alternate between two heights b apart.
        for (size_t i = 1; i < pl.points.size(); ++i)
            CHECK(std::abs(std::abs(pl.points[i].y() - pl.points[i - 1].y()) - b) <= 2);
    }
    CHECK(rows > 0);
    CHECK(walls > 0);
}

TEST_CASE("Auxetic infill covers about the requested share of an area", "[FillAuxetic]")
{
    const double density = GENERATE(0.15, 0.3);
    const double spacing = 0.45;
    const AuxeticCell cell = auxetic_cell(spacing, density);
    const coord_t side = scaled<coord_t>(60.);
    const Polygon square({ Point(0, 0), Point(side, 0), Point(side, side), Point(0, side) });
    const Polylines clipped = intersection_pl(auxetic_pattern(cell, Point(0, 0), Point(side, side)), Polygons{ square });
    double length = 0.;
    for (const Polyline &pl : clipped)
        length += unscaled(pl.length());
    // Edge cells make it inexact on a finite square.
    CHECK_THAT(length * spacing / (60. * 60.), WithinRel(density, 0.12));
}
