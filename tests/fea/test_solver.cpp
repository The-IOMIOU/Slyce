// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
//
// The solver against closed-form answers (the validation plan of decision record 0004).
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <stdexcept>

#include <Eigen/LU>

#include "fea/Solver.hpp"

#include "fea_test_utils.hpp"

using namespace Fea;
using namespace Fea::Test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE("A cantilever bends and is stressed as beam theory says", "[Solver]")
{
    const double L = 100., side = 10., E = 2000., force = 10.;
    Problem      problem;
    problem.mesh     = box({ L, side, side }, 30, 4, 4);
    problem.material = Material::isotropic(E, 0.3, 30.);
    problem.supports = { { face(0, 0.) } };
    problem.forces   = { { face(0, L), { 0., 0., -force } } };
    const Result result = solve(problem);

    const double I      = std::pow(side, 4) / 12.;
    const double bend   = force * L * L * L / (3. * E * I);
    const double shear  = force * L / (5. / 6. * E / 2.6 * side * side);
    const int    tip    = nearest_vertex(problem.mesh, { L, side / 2., side / 2. });
    CHECK_THAT(result.displacement[tip].z(), WithinRel(-(bend + shear), 0.01));
    // Half way along, away from the clamp: M = F L / 2, top surface in tension.
    const int    middle = nearest_vertex(problem.mesh, { L / 2., side / 2., side });
    const double lever  = L - problem.mesh.vertices[middle].x();
    CHECK_THAT(result.stress[middle](0), WithinRel(force * lever * (side / 2.) / I, 0.02));
    CHECK(result.weakest_at_support);
}

TEST_CASE("A layered block stretches by its stiffness in each direction", "[Solver]")
{
    const int      axis   = GENERATE(0, 1, 2);
    const Material m      = layered_test_material();
    const double   stress = 5.;
    const Vector3d size(10., 12., 14.);
    Problem        problem;
    problem.mesh     = box(size, 3, 3, 3);
    problem.material = m;
    problem.supports = sliding_corner();
    const double area = size.prod() / size(axis);
    problem.forces   = { { face(axis, size(axis)), stress * area * Vector3d::Unit(axis) } };
    const Result result = solve(problem);

    const Voigt  strain = stiffness(m, Vector3d::UnitZ()).inverse() * (stress * Voigt::Unit(axis));
    const int    corner = nearest_vertex(problem.mesh, size);
    for (int c = 0; c < 3; ++c) {
        INFO("pulled along " << axis << ", moved along " << c);
        CHECK_THAT(result.displacement[corner](c), WithinRel(strain(c) * size(c), 1e-5));
    }
    CHECK_THAT(result.safety_factor, WithinRel((axis == 2 ? m.strength_across : m.strength_layer) / stress, 1e-5));
    CHECK(result.mode == (axis == 2 ? FailureMode::BetweenLayers : FailureMode::InLayer));
}

// Layers at 45 degrees: pulling also shears the bar, which a material equal in all directions never does.
TEST_CASE("A bar printed at an angle stretches by the tilted stiffness", "[Solver]")
{
    const double   L = 80., side = 8., stress = 5.;
    const Vector3d normal(1., 0., 1.);
    Problem        problem;
    problem.mesh         = box({ L, side, side }, 30, 3, 3);
    problem.material     = layered_test_material();
    problem.layer_normal = normal;
    problem.supports     = { { face(0, 0.) } };
    problem.forces       = { { face(0, L), { stress * side * side, 0., 0. } } };
    const Result result = solve(problem);

    const auto moved = [&](double x) { return result.displacement[nearest_vertex(problem.mesh, { x, side / 3., side / 3. })].x(); };
    const auto at    = [&](double x) { return problem.mesh.vertices[nearest_vertex(problem.mesh, { x, side / 3., side / 3. })].x(); };
    const Matrix6 compliance = stiffness(problem.material, normal).inverse();
    CHECK_THAT((moved(56.) - moved(24.)) / (at(56.) - at(24.)), WithinRel(compliance(0, 0) * stress, 0.01));
}

TEST_CASE("A heated bar between two walls is squeezed by E alpha dT", "[Solver]")
{
    const double E = 2000., alpha = 7e-5, heating = 20.;
    Problem      problem;
    problem.mesh     = box({ 40., 5., 5. }, 8, 2, 2);
    problem.material = Material::isotropic(E, 0.3, 30., alpha);
    problem.supports = sliding_corner();
    problem.supports.push_back({ face(0, 40.), true, false, false });
    problem.heating = heating;
    const Result result = solve(problem);
    for (const Voigt &s : result.stress)
        REQUIRE_THAT(s(0), WithinRel(-E * alpha * heating, 1e-5));
}

TEST_CASE("A free part grows when heated and stays unstressed", "[Solver]")
{
    Problem problem;
    problem.mesh     = box({ 10., 10., 10. }, 2, 2, 2);
    problem.material = layered_test_material();
    problem.supports = sliding_corner();
    problem.heating  = 30.;
    const Result   result = solve(problem);
    const Vector3d corner = result.displacement[nearest_vertex(problem.mesh, { 10., 10., 10. })];
    CHECK_THAT(corner.x(), WithinRel(10. * 30. * problem.material.alpha_layer, 1e-5));
    CHECK_THAT(corner.z(), WithinRel(10. * 30. * problem.material.alpha_across, 1e-5));
    for (const Voigt &s : result.stress)
        REQUIRE_THAT(s.norm(), WithinAbs(0., 1e-4));
}

// A quarter of a closed cylinder. The ends push along the axis with the pressure on their area.
TEST_CASE("A thin cylinder under gas pressure carries p r / t around and half of that along", "[Solver]")
{
    const double inner = 20., wall = 1., length = 10., pressure = 0.5;
    Problem      problem;
    problem.mesh = stack(square(48, 2), 6, [&](const Eigen::Vector2d &p, double k) {
        const double r = inner + wall * p.y(), a = p.x() * M_PI / 2.;
        return Vector3d(r * std::cos(a), r * std::sin(a), length * k);
    });
    problem.material  = Material::isotropic(2000., 0.35, 30.);
    problem.supports  = sliding_corner();
    problem.pressures = { { [&](const Vector3d &c, const Vector3d &n) { return std::abs(n.z()) < 0.5 && c.head<2>().norm() < inner + 0.1 * wall && c.head<2>().dot(n.head<2>()) < 0.; }, pressure } };
    problem.forces    = { { face(2, length), { 0., 0., pressure * M_PI * inner * inner / 4. } } };
    const Result result = solve(problem);

    const double middle = inner + wall / 2.;
    const int    v      = nearest_vertex(problem.mesh, { middle * std::cos(M_PI / 4.), middle * std::sin(M_PI / 4.), length / 2. });
    const Voigt &s      = result.stress[v];
    // At 45 degrees the direction around the cylinder is (-1, 1) / sqrt 2.
    const double around = 0.5 * (s(0) + s(1)) - s(5);
    CHECK_THAT(around, WithinRel(pressure * middle / wall, 0.03));
    // Lame's exact answer for any wall: along, the end force over the wall's area; around, more near the inside.
    const double outer = inner + wall;
    const double along = pressure * inner * inner / (outer * outer - inner * inner);
    CHECK_THAT(s(2), WithinRel(along, 0.005));
    CHECK_THAT(around, WithinRel(along * (1. + outer * outer / (middle * middle)), 0.005));
}

// An eighth of a hollow ball (Lame's solution for thick spheres).
TEST_CASE("A thick ball under gas pressure is stressed as Lame found", "[Solver]")
{
    const double inner = 10., outer = 15., pressure = 2.;
    Problem      problem;
    problem.mesh = stack(triangle(14), 8, [&](const Eigen::Vector2d &p, double k) {
        return Vector3d(Vector3d(p.x(), p.y(), 1. - p.x() - p.y()).normalized() * (inner + (outer - inner) * k));
    });
    problem.material  = Material::isotropic(2000., 0.35, 30.);
    problem.supports  = sliding_corner();
    problem.pressures = { { [&](const Vector3d &c, const Vector3d &n) { return c.norm() < inner + 0.1 && c.dot(n) < 0.; }, pressure } };
    const Result result = solve(problem);

    const double ratio = std::pow(inner, 3) / (std::pow(outer, 3) - std::pow(inner, 3));
    for (const double r : { inner, 12.5, outer }) {
        const Vector3d out  = Vector3d::Ones().normalized();
        const Voigt   &s    = result.stress[nearest_vertex(problem.mesh, r * out)];
        // Any direction across `out` carries the same stress; the sum of all three directions is fixed.
        const double   radial = (s(0) + s(1) + s(2) + 2. * (s(3) + s(4) + s(5))) / 3.;
        const double   around = 0.5 * (s(0) + s(1) + s(2) - radial);
        const double   r_at   = problem.mesh.vertices[nearest_vertex(problem.mesh, r * out)].norm();
        INFO("radius " << r_at);
        CHECK_THAT(around, WithinRel(pressure * ratio * (1. + std::pow(outer / r_at, 3) / 2.), 0.03));
        CHECK_THAT(radial, WithinAbs(pressure * ratio * (1. - std::pow(outer / r_at, 3)), 0.03 * pressure));
    }
}

TEST_CASE("A part standing on its base carries its own weight", "[Solver]")
{
    const double height = 50., weight = 1.2e-5;
    Problem      problem;
    problem.mesh       = box({ 10., 10., height }, 2, 2, 10);
    problem.material   = Material::isotropic(2000., 0., 30.);
    problem.supports   = { { face(2, 0.) } };
    problem.body_force = { 0., 0., -weight };
    const Result result = solve(problem);
    const int    base   = nearest_vertex(problem.mesh, { 5., 5., 0. });
    CHECK_THAT(result.stress[base](2), WithinRel(-weight * height, 1e-4));
}

TEST_CASE("Set-ups without one clear answer are refused", "[Solver]")
{
    Problem problem;
    problem.mesh     = box({ 10., 10., 10. }, 2, 2, 2);
    problem.material = layered_test_material();
    problem.forces   = { { face(0, 10.), { 1., 0., 0. } } };
    SECTION("nothing holds the part") {
        CHECK_THROWS_AS(solve(problem), std::invalid_argument);
    }
    SECTION("the part can still slide") {
        problem.supports = { { face(0, 0.), true, false, false } };
        CHECK_THROWS_AS(solve(problem), std::invalid_argument);
    }
    SECTION("the load touches nothing") {
        problem.supports = { { face(0, 0.) } };
        problem.forces.push_back({ face(0, 99.), { 1., 0., 0. } });
        CHECK_THROWS_AS(solve(problem), std::invalid_argument);
    }
    SECTION("there is no part") {
        problem.supports = { { face(0, 0.) } };
        problem.mesh     = {};
        CHECK_THROWS_AS(solve(problem), std::invalid_argument);
    }
}

TEST_CASE("A running simulation can be canceled", "[Solver]")
{
    Problem problem;
    problem.mesh     = box({ 10., 10., 10. }, 3, 3, 3);
    problem.material = layered_test_material();
    problem.supports = { { face(0, 0.) } };
    problem.forces   = { { face(0, 10.), { 1., 0., 0. } } };
    int calls = 0;
    CHECK_THROWS_AS(solve(problem, [&calls] { return ++calls < 3; }), Canceled);
    CHECK(calls == 3);
}
