// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "libslic3r/NonplanarFeasibility.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/TriangleMesh.hpp"

#include <admesh/stl.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstddef>

using namespace Slic3r;
using namespace Slic3r::Nonplanar;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kPi = 3.14159265358979323846;
double deg(double d) { return d * kPi / 180.; }

// A wedge length x width, its top face rising at slope_deg along +X, then turned by turn_deg about Z.
// Faces 0-1: the sloped top; 2-3: bottom; 4-5: back wall; 6-7: side walls.
indexed_triangle_set wedge(double slope_deg, double turn_deg = 0., double length = 20., double width = 10.)
{
    const double         h = length * std::tan(deg(slope_deg));
    indexed_triangle_set its;
    its.vertices = { { 0.f, 0.f, 0.f },           { float(length), 0.f, 0.f },          { float(length), 0.f, float(h) },
                     { 0.f, float(width), 0.f }, { float(length), float(width), 0.f }, { float(length), float(width), float(h) } };
    its.indices  = { { 0, 2, 5 }, { 0, 5, 3 }, { 0, 4, 1 }, { 0, 3, 4 }, { 1, 4, 5 }, { 1, 5, 2 }, { 0, 1, 2 }, { 3, 5, 4 } };
    const float c = float(std::cos(deg(turn_deg))), s = float(std::sin(deg(turn_deg)));
    for (auto &v : its.vertices)
        v = stl_vertex(c * v.x() - s * v.y(), s * v.x() + c * v.y(), v.z());
    return its;
}

} // namespace

TEST_CASE("The steepest followable slope is set by the head tier's reach in the uphill direction", "[NonplanarFeasibility]")
{
    const HeadProfile head      = HeadProfile::bambu_x1_p1_stock_sock();
    const double      clearance = 2.0 - 0.5; // sock face height minus margin

    CHECK_THAT(max_followable_slope(head, Vec2d(1., 0.)), WithinAbs(std::atan(clearance / 5.3), 1e-12));
    CHECK_THAT(max_followable_slope(head, Vec2d(-3., 0.)), WithinAbs(std::atan(clearance / 5.3), 1e-12));
    CHECK_THAT(max_followable_slope(head, Vec2d(0., 1.)), WithinAbs(std::atan(clearance / 7.2), 1e-12));
    // Along the diagonal the rectangle's corner reaches farthest.
    const double corner = (5.3 + 7.2) / std::sqrt(2.);
    CHECK_THAT(max_followable_slope(head, Vec2d(1., 1.)), WithinAbs(std::atan(clearance / corner), 1e-12));
}

TEST_CASE("A wedge's top is followable up to the head's limit and too steep beyond it", "[NonplanarFeasibility]")
{
    const HeadProfile head  = HeadProfile::bambu_x1_p1_stock_sock();
    const double      limit = std::atan(1.5 / 5.3) * 180. / kPi; // about 15.8 degrees along X
    const double      slope = GENERATE(5., 10., 15., 17., 25., 45.);
    AnalysisParams    params;
    params.layer_height = 0.2;

    const Report report = analyse(wedge(slope), head, params);
    REQUIRE(report.facets.size() == 8);
    for (size_t f = 0; f < 2; ++f) {
        const FacetInfo &top = report.facets[f];
        CHECK_THAT(top.slope_deg, WithinAbs(slope, 1e-3));
        CHECK_THAT(top.limit_deg, WithinAbs(limit, 1e-3));
        CHECK(top.cls == (slope <= limit ? SurfaceClass::Followable : SurfaceClass::TooSteep));
        CHECK_THAT(top.step_width, WithinRel(0.2 / std::tan(deg(slope)), 1e-4));
    }
    for (size_t f = 2; f < 8; ++f)
        CHECK(report.facets[f].cls == SurfaceClass::NotTopSurface);

    const double top_area = 20. / std::cos(deg(slope)) * 10.;
    const SurfaceClass expected = slope <= limit ? SurfaceClass::Followable : SurfaceClass::TooSteep;
    CHECK_THAT(report.area_of(expected), WithinRel(top_area, 1e-4));
    CHECK_THAT(report.area_of(SurfaceClass::Flat), WithinAbs(0., 1e-9));
}

TEST_CASE("The same slope can be followable along X and too steep along Y", "[NonplanarFeasibility]")
{
    // The sock reaches 5.3 mm along X and 7.2 mm along Y, so 14 degrees fits only along X.
    const HeadProfile head = HeadProfile::bambu_x1_p1_stock_sock();
    CHECK(analyse(wedge(14.), head).facets[0].cls == SurfaceClass::Followable);
    CHECK(analyse(wedge(14., 90.), head).facets[0].cls == SurfaceClass::TooSteep);
    CHECK(analyse(wedge(14., 180.), head).facets[0].cls == SurfaceClass::Followable);
}

TEST_CASE("A cube has one flat top and no other top surface", "[NonplanarFeasibility]")
{
    const Report report = analyse(its_make_cube(10., 10., 10.), HeadProfile::bambu_x1_p1_stock_sock());
    CHECK_THAT(report.area_of(SurfaceClass::Flat), WithinRel(100., 1e-6));
    CHECK_THAT(report.area_of(SurfaceClass::NotTopSurface), WithinRel(500., 1e-6));
    CHECK_THAT(report.area_of(SurfaceClass::Followable), WithinAbs(0., 1e-9));
    CHECK_THAT(report.area_of(SurfaceClass::TooSteep), WithinAbs(0., 1e-9));
}

TEST_CASE("A sphere's upper cap is followable and its steeper band is not", "[NonplanarFeasibility]")
{
    const HeadProfile head      = HeadProfile::bambu_x1_p1_stock_sock();
    const double      most_deg  = std::atan(1.5 / 5.3) * 180. / kPi;
    const double      least_deg = std::atan(1.5 / ((5.3 + 7.2) / std::sqrt(2.))) * 180. / kPi;
    const Report      report    = analyse(its_make_sphere(10., deg(3.)), head);

    CHECK(report.area_of(SurfaceClass::Followable) > 0.);
    CHECK(report.area_of(SurfaceClass::TooSteep) > 0.);
    for (const FacetInfo &f : report.facets) {
        if (f.cls == SurfaceClass::Followable) {
            CHECK(f.slope_deg <= f.limit_deg);
            CHECK(f.slope_deg <= most_deg + 1e-3);
        } else if (f.cls == SurfaceClass::TooSteep) {
            CHECK(f.slope_deg > f.limit_deg);
            CHECK(f.slope_deg > least_deg - 1e-3);
        }
    }
}

TEST_CASE("No slope is followable when the margin uses up the head's clearance", "[NonplanarFeasibility]")
{
    HeadProfile head = HeadProfile::bambu_x1_p1_stock_sock();
    head.margin      = 2.0;
    CHECK_THAT(max_followable_slope(head, Vec2d(1., 0.)), WithinAbs(0., 1e-12));
    const Report report = analyse(wedge(3.), head);
    CHECK(report.facets[0].cls == SurfaceClass::TooSteep);
}
