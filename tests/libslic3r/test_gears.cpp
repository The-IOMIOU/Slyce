// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

#include "libslic3r/BoundingBox.hpp"
#include "libslic3r/ClipperUtils.hpp"
#include "libslic3r/ExPolygon.hpp"
#include "libslic3r/Gearbox.hpp"
#include "libslic3r/Gears.hpp"
#include "libslic3r/TriangleMesh.hpp"
#include "libslic3r/libslic3r.h"

using namespace Slic3r;
using namespace Slic3r::Gears;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kPi = 3.14159265358979323846;

double area_mm2(const ExPolygons &ex)
{
    double a = 0;
    for (const ExPolygon &e : ex)
        a += e.area();
    return a * SCALING_FACTOR * SCALING_FACTOR;
}

GearSpec spur(int teeth, double module = 1.0)
{
    GearSpec s;
    s.teeth     = teeth;
    s.module    = module;
    s.style     = GearStyle::Spur;
    s.bore.type = BoreType::None;
    return s;
}

// Puts a pair side by side as it meshes: pinion at the origin with a tooth on +X turned by `turn`, gear at
// (centre, 0) with a gap facing the pinion, turned back by the ratio. Returns the overlap in mm^2.
double mesh_overlap(const GearPair &p, double turn)
{
    ExPolygon a = gear_section(p.pinion), b = gear_section(p.gear);
    a.rotate(turn);
    b.rotate(kPi + kPi / p.gear.teeth - turn * p.pinion.teeth / p.gear.teeth);
    b.translate(Point(scaled<coord_t>(p.center_distance), 0));
    return area_mm2(intersection_ex(a, b));
}

} // namespace

TEST_CASE("Involute relations invert and give the standard centre distance", "[Gears]")
{
    for (double a : {0.05, 0.3, 0.6})
        CHECK_THAT(inverse_involute(involute(a)), WithinAbs(a, 1e-10));
    // x_min = 1 - z sin^2(20 deg) / 2: about 17 teeth need no shift.
    CHECK_THAT(min_profile_shift(17, 20), WithinAbs(0.0055, 1e-3));
    CHECK(min_profile_shift(10, 20) > 0.4);
    // No shift: the standard centre distance.
    CHECK_THAT(center_distance(12, 36, 1.0, 0.0, 20), WithinAbs(24.0, 1e-9));
    const auto sum = shift_sum_for_center(15, 33, 1.0, 24.5, 20);
    REQUIRE(sum);
    CHECK_THAT(center_distance(15, 33, 1.0, *sum, 20), WithinAbs(24.5, 1e-9));
}

TEST_CASE("Generated tooth has the tip, root and pitch thickness of its spec", "[Gears]")
{
    GearSpec  s = spur(20, 2.0);
    s.backlash  = 0.1;
    const GearRadii g = gear_radii(s);
    CHECK_THAT(g.pitch, WithinAbs(20.0, 1e-9));
    CHECK_THAT(g.tip, WithinAbs(22.0, 1e-9));
    CHECK_THAT(g.root, WithinAbs(17.5, 1e-9));

    const ExPolygon sec = gear_section(s);
    REQUIRE(!sec.empty());
    // Farthest and nearest outline points are the tip and root circles.
    double rmin = 1e9, rmax = 0;
    for (const Point &p : sec.contour.points) {
        const double r = unscale(p).norm();
        rmin = std::min(rmin, r);
        rmax = std::max(rmax, r);
    }
    CHECK_THAT(rmax, WithinAbs(g.tip, 0.01));
    CHECK_THAT(rmin, WithinAbs(g.root, 0.02));
    // On the pitch circle the teeth fill (pi m / 2 - backlash) of every pi m.
    int inside = 0;
    const int n = 20000;
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * kPi * (i + 0.5) / n;
        inside += sec.contains(Point(scaled<coord_t>(g.pitch * std::cos(a)), scaled<coord_t>(g.pitch * std::sin(a))));
    }
    CHECK_THAT(double(inside) / n, WithinAbs((kPi * 2.0 / 2.0 - 0.1) / (kPi * 2.0), 0.003));
    CHECK_THAT(tooth_thickness_at(s, g.pitch), WithinAbs(kPi - 0.1, 1e-9));
}

TEST_CASE("Tip is cut back when a shifted tooth would end in a point", "[Gears]")
{
    GearSpec s       = spur(8);
    s.profile_shift  = 1.0;
    const GearRadii g = gear_radii(s);
    CHECK(g.tip < g.pitch + 2.0 * s.module);
    CHECK(tooth_thickness_at(s, g.tip) >= 0.2 * s.module - 1e-6);
}

TEST_CASE("Lewis form factor grows with tooth count and profile shift", "[Gears]")
{
    // Textbook Y is for the full tooth, so compare without backlash. Backlash is a fixed thinning in mm, so with
    // it a small module's tooth is relatively thinner and weaker, which the strength estimate keeps.
    auto full = [](int teeth, double module = 1.0) {
        GearSpec s = spur(teeth, module);
        s.backlash = 0.0;
        return s;
    };
    // The usual value for 20 teeth is about 0.32 (EES fit to Shigley: 0.3192). Our tooth comes out somewhat
    // lower, which errs on the safe side; decision 0023 records the difference.
    const double y20 = lewis_form_factor(full(20));
    CHECK(y20 > 0.3192 * 0.8);
    CHECK(y20 < 0.3192 * 1.1);
    // Bigger gears have stronger teeth, and the module does not change Y.
    CHECK(lewis_form_factor(full(12)) < y20);
    CHECK(y20 < lewis_form_factor(full(50)));
    CHECK_THAT(lewis_form_factor(full(20, 2.0)), WithinRel(y20, 0.02));
    // Backlash thins the tooth, more so at a small module.
    CHECK(lewis_form_factor(spur(20)) < y20);
    CHECK(lewis_form_factor(spur(20)) < lewis_form_factor(spur(20, 2.0)));
    // Profile shift against undercut makes a small pinion's tooth stronger.
    GearSpec shifted      = spur(10);
    shifted.profile_shift = min_profile_shift(10, 20);
    CHECK(lewis_form_factor(shifted) > lewis_form_factor(spur(10)));
    // sigma = F / (b m Y)
    GearSpec s   = spur(20);
    s.face_width = 6.0;
    CHECK_THAT(tooth_break_force(s, 65.0), WithinRel(65.0 * 6.0 * 1.0 * lewis_form_factor(s), 1e-9));
}

TEST_CASE("Bore holes follow the shaft, the fit and the ribs", "[Gears]")
{
    Bore b;
    b.shaft_diameter = 3.0;
    b.fit_clearance  = 0.1;
    const double r   = 1.55;
    const double round_area = bore_polygon(b).area() * SCALING_FACTOR * SCALING_FACTOR;
    CHECK_THAT(round_area, WithinRel(kPi * r * r, 0.01));
    b.crush_ribs = 3;
    CHECK(bore_polygon(b).area() * SCALING_FACTOR * SCALING_FACTOR < round_area);
    b.crush_ribs = 0;
    b.type       = BoreType::DFlat;
    CHECK(bore_polygon(b).area() * SCALING_FACTOR * SCALING_FACTOR < round_area);
    b.type = BoreType::None;
    CHECK(bore_polygon(b).empty());

    GearSpec s = spur(30);
    s.bore     = Bore{};
    REQUIRE(gear_section(s).holes.size() == 1);
}

TEST_CASE("Gear meshes are closed", "[Gears]")
{
    for (GearStyle style : {GearStyle::Spur, GearStyle::Helical, GearStyle::Herringbone}) {
        GearSpec s   = spur(18);
        s.style      = style;
        s.bore       = Bore{};
        s.face_width = 5.0;
        const indexed_triangle_set its = gear_mesh(s);
        REQUIRE(!its.empty());
        CHECK(its_num_open_edges(its) == 0);
        const double area = gear_section(s).area() * SCALING_FACTOR * SCALING_FACTOR;
        CHECK_THAT(double(its_volume(its)), WithinRel(area * s.face_width, 0.02));
        const BoundingBoxf3 bb = bounding_box(its);
        CHECK_THAT(bb.min.z(), WithinAbs(0.0, 1e-6));
        CHECK_THAT(bb.max.z(), WithinAbs(5.0, 1e-5));
    }
}

TEST_CASE("Pairs mesh without touching", "[Gears]")
{
    SECTION("standard pair, pinion shifted against undercut")
    {
        auto p = make_pair(spur(12), spur(36));
        REQUIRE(p);
        CHECK_THAT(p->pinion.profile_shift, WithinAbs(min_profile_shift(12, 20), 1e-9));
        CHECK_THAT(p->pinion.profile_shift + p->gear.profile_shift, WithinAbs(0.0, 1e-9));
        CHECK_THAT(p->center_distance, WithinAbs(24.0, 1e-9));
        CHECK(p->contact_ratio > 1.1);
        for (double turn : {0.0, 0.07, 0.15, 0.31})
            CHECK(mesh_overlap(*p, turn) < 1e-3);
    }
    SECTION("ratio and centres given")
    {
        PairRequest req;
        req.ratio        = 3.0;
        req.center       = 30.0;
        req.base         = spur(20);
        const auto found = pairs_for_ratio_and_center(req);
        REQUIRE(!found.empty());
        for (const GearPair &p : found) {
            CHECK_THAT(p.center_distance, WithinAbs(30.0, 1e-6));
            CHECK_THAT(p.ratio(), WithinRel(3.0, 0.03));
            CHECK(p.contact_ratio >= 1.1);
        }
        const GearPair &best = found.front();
        for (double turn : {0.0, 0.05, 0.2})
            CHECK(mesh_overlap(best, turn) < 1e-3);
        // Herringbone mates twist the other way.
        CHECK_THAT(best.gear.helix_angle_deg, WithinAbs(-best.pinion.helix_angle_deg, 1e-12));
    }
    SECTION("teeth that can't make the distance")
    {
        CHECK(!make_pair(spur(20), spur(40), 45.0)); // standard 30 mm; 15 mm more is far beyond any shift
    }
}

TEST_CASE("Torque estimate follows ratio, efficiency and the weakest tooth", "[Gearbox]")
{
    auto p = make_pair(spur(10), spur(50));
    REQUIRE(p);
    MotorSpec motor;
    motor.stall_torque_nm = 0.02;
    motor.no_load_rpm     = 1000.0;
    const TorqueReport r  = estimate_torque({*p}, motor, 0.9, 65.0);
    CHECK_THAT(r.ratio, WithinAbs(5.0, 1e-12));
    CHECK_THAT(r.output_no_load_rpm, WithinAbs(200.0, 1e-9));
    CHECK_THAT(r.output_stall_torque_nm, WithinAbs(0.02 * 5.0 * 0.9, 1e-12));
    CHECK_THAT(r.output_peak_power_w, WithinRel(0.045 * 100.0 * 2.0 * kPi / 60.0, 1e-9));
    REQUIRE(r.stages.size() == 1);
    // The weaker tooth is the small pinion's.
    CHECK(r.stages[0].pinion_lewis_y < r.stages[0].gear_lewis_y);
    const double r_w = p->center_distance * 10.0 / 60.0;
    CHECK_THAT(r.break_output_torque_nm, WithinRel(r.stages[0].break_force_n * r_w / 1000.0 * 5.0 * 0.9, 1e-9));
    CHECK_THAT(r.safety_factor, WithinRel(r.break_output_torque_nm / r.output_stall_torque_nm, 1e-12));
}

TEST_CASE("Gearbox fits its gears inside the enclosure", "[Gearbox]")
{
    GearboxRequest req;
    req.ratio = 20.0;
    req.motor.stall_torque_nm = 0.03;
    const GearboxDesign d = design_gearbox(req);
    REQUIRE(d.ok());
    CHECK(d.stages.size() == 2);
    CHECK_THAT(d.ratio, WithinRel(20.0, 0.03));
    for (const GearboxStage &st : d.stages)
        CHECK_THAT((d.shafts[st.driven_shaft] - d.shafts[st.driver_shaft]).norm(), WithinAbs(st.pair.center_distance, 1e-6));

    int gears = 0, bases = 0, lids = 0;
    for (const GearboxPart &part : d.parts) {
        CHECK(its_num_open_edges(part.mesh) == 0);
        CHECK(part.mesh.properties.size() == part.mesh.indices.size());
        // Every part prints standing on the bed.
        CHECK_THAT(double(bounding_box(part.mesh).min.z()), WithinAbs(0.0, 1e-5));
        indexed_triangle_set placed = part.mesh;
        its_transform(placed, part.assembled);
        const BoundingBoxf3 bb = bounding_box(placed);
        switch (part.kind) {
        case GearboxPart::Kind::MotorPinion:
        case GearboxPart::Kind::CompoundGear:
        case GearboxPart::Kind::OutputGear:
            ++gears;
            // Inside the walls and between floor and lid.
            CHECK(bb.min.x() > d.inner.min.x());
            CHECK(bb.max.x() < d.inner.max.x());
            CHECK(bb.min.y() > d.inner.min.y());
            CHECK(bb.max.y() < d.inner.max.y());
            CHECK(bb.min.z() >= req.floor_thickness - 1e-4);
            CHECK(bb.max.z() <= req.floor_thickness + d.inner_height + 1e-4);
            break;
        case GearboxPart::Kind::Base: ++bases; break;
        case GearboxPart::Kind::Lid:
            ++lids;
            // Turned over, the lid sits on the walls.
            CHECK_THAT(double(bb.max.z()), WithinAbs(2.0 * req.floor_thickness + d.inner_height, 1e-4));
            CHECK_THAT(double(bb.min.x()), WithinAbs(d.inner.min.x() - req.wall, 1e-3));
            CHECK_THAT(double(bb.max.y()), WithinAbs(d.inner.max.y() + req.wall, 1e-3));
            break;
        default: break;
        }
    }
    CHECK(gears == 3);
    CHECK(bases == 1);
    CHECK(lids == 1);

    CHECK_THAT(d.torque.output_stall_torque_nm, WithinRel(0.03 * d.ratio * 0.81, 1e-9));
    CHECK(d.torque.break_output_torque_nm > 0);
    CHECK(d.torque.weakest_stage >= 0);
}

TEST_CASE("Gearbox shafts land on the chosen grid", "[Gearbox]")
{
    GearboxRequest req;
    req.ratio = 9.0;
    req.grid  = 8.0;
    const GearboxDesign d = design_gearbox(req);
    REQUIRE(d.ok());
    for (const Vec2d &s : d.shafts) {
        CHECK_THAT(std::remainder(s.x(), 8.0), WithinAbs(0.0, 1e-9));
        CHECK_THAT(std::remainder(s.y(), 8.0), WithinAbs(0.0, 1e-9));
    }
    for (const GearboxStage &st : d.stages)
        CHECK_THAT((d.shafts[st.driven_shaft] - d.shafts[st.driver_shaft]).norm(), WithinAbs(st.pair.center_distance, 1e-6));
}

TEST_CASE("Gearbox refuses what it can't build", "[Gearbox]")
{
    GearboxRequest req;
    req.ratio = 0.0;
    CHECK(design_gearbox(req).problem == GearboxProblem::BadRequest);
    // Two stages, so the second pinion sits on a middle shaft. A 12 mm shaft's hub (7.75 mm radius) does not fit
    // inside the root of any module-1 pinion small enough to reach about 4.5:1 with at most 80 teeth.
    req.ratio          = 20.0;
    req.shaft_diameter = 12.0;
    CHECK(design_gearbox(req).problem == GearboxProblem::ShaftTooBigForPinion);
}
