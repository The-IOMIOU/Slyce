// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "libslic3r/NonplanarCollision.hpp"
#include "libslic3r/NonplanarFeasibility.hpp"
#include "libslic3r/Point.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace Slic3r;
using namespace Slic3r::Nonplanar;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kPi        = 3.14159265358979323846;
constexpr double kLine      = 0.4;
constexpr double kLayer     = 0.2;
// Values the P1S presets give for the rest of the head.
constexpr double kNozzleH   = 4.2;
constexpr double kClearance = 68.;

void travel(std::vector<SweepMove> &moves, double x, double y, double z) { moves.push_back({ Vec3d(x, y, z), false, 0.f }); }
void extrude(std::vector<SweepMove> &moves, double x, double y, double z) { moves.push_back({ Vec3d(x, y, z), true, float(kLine) }); }

// A solid block x0..x1 by y0..y1 printed in planar layers up to `height`, lines along X.
void block(std::vector<SweepMove> &moves, double x0, double x1, double y0, double y1, double height)
{
    for (double z = kLayer; z <= height + 1e-9; z += kLayer)
        for (double y = y0; y <= y1 + 1e-9; y += kLine) {
            travel(moves, x0, y, z);
            extrude(moves, x1, y, z);
        }
}

} // namespace

TEST_CASE("Planar layers never touch the head", "[NonplanarCollision]")
{
    std::vector<SweepMove> moves;
    block(moves, 100., 120., 100., 120., 6.);
    travel(moves, 100., 100., 20.);
    const SweepResult r = sweep(moves, Vec3d(0., 0., 10.), sweep_head_bambu_x1_p1(kNozzleH, kClearance));
    CHECK(r.ok());
    CHECK(r.moves_checked == moves.size());
}

TEST_CASE("A low move beside a tall part hits the head part that reaches it", "[NonplanarCollision]")
{
    // A 10 mm tall wall along X at y = 100, then a move at z = 0.2 parallel to it.
    std::vector<SweepMove> moves;
    block(moves, 100., 140., 100., 100.4, 10.);
    const double gap   = GENERATE(3., 10., 80.);
    // Go up and over first, then straight down, so only the low move itself can collide.
    travel(moves, 100., 100.4 + gap, 20.);
    travel(moves, 100., 100.4 + gap, 0.2);
    travel(moves, 140., 100.4 + gap, 0.2);

    const HeadProfile head = sweep_head_bambu_x1_p1(kNozzleH, kClearance);
    const SweepResult r    = sweep(moves, Vec3d(0., 0., 20.), head);
    if (gap < 7.2) {
        // Within the sock's reach along Y (7.2 mm): the sock, 2.0 mm above the tip less the 0.5 mm margin.
        REQUIRE(! r.ok());
        CHECK(r.collisions.front().tier == 0);
        CHECK_THAT(r.collisions.front().plastic_top, WithinAbs(10., 1e-4));
        CHECK_THAT(r.collisions.front().depth, WithinAbs(10. - (0.2 + 2.0 - 0.5), 1e-4));
    } else if (gap < kClearance) {
        // Past the sock but within the head's clearance radius: the head body, 4.2 mm above the tip.
        REQUIRE(! r.ok());
        CHECK(r.collisions.front().tier == 1);
        CHECK_THAT(r.collisions.front().depth, WithinAbs(10. - (0.2 + kNozzleH - 0.5), 1e-4));
    } else {
        CHECK(r.ok());
    }
}

TEST_CASE("The nozzle may not plough through printed plastic", "[NonplanarCollision]")
{
    std::vector<SweepMove> moves;
    travel(moves, 50., 50., 1.0);
    extrude(moves, 50., 70., 1.0);
    travel(moves, 40., 60., 0.5);
    travel(moves, 60., 60., 0.5);
    const SweepResult r = sweep(moves, Vec3d(0., 0., 5.), HeadProfile::bambu_x1_p1_stock_sock());
    REQUIRE(! r.ok());
    CHECK(r.collisions.front().tier == -1);
    CHECK(r.collisions.front().move_index == 3);
}

TEST_CASE("Sloped layers clear the sock up to the slope the facet check allows", "[NonplanarCollision]")
{
    // Three non-planar layers on a ramp rising along X, lines along Y printed uphill. The sock reaches
    // 5.3 mm along X with 1.5 mm to spare, so the previous layer clears it up to about 15.8 degrees.
    const double slope = GENERATE(8., 12., 22., 30.);
    const double t     = std::tan(slope * kPi / 180.);
    std::vector<SweepMove> moves;
    for (int layer = 1; layer <= 3; ++layer)
        for (double x = 100.; x <= 130. + 1e-9; x += kLine) {
            const double z = layer * kLayer + (x - 100.) * t;
            travel(moves, x, 100., z);
            extrude(moves, x, 115., z);
        }
    const HeadProfile head  = HeadProfile::bambu_x1_p1_stock_sock();
    const double      limit = max_followable_slope(head, Vec2d(1., 0.)) * 180. / kPi;
    const SweepResult r     = sweep(moves, Vec3d(100., 100., 20.), head);
    if (slope < limit - 2.) {
        CHECK(r.ok());
    } else if (slope > limit + 2.) {
        // The sock hits, and on steep slopes the nozzle's own flat tip already drags through the bead
        // just uphill; whichever is found first, the move is refused.
        CHECK_FALSE(r.ok());
    }
}
