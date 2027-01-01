// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

#include <Eigen/Geometry>

#include "fea/Mesher.hpp"
#include "fea/Solver.hpp"

#include "fea_test_utils.hpp"

using namespace Fea;
using namespace Fea::Test;
using Catch::Matchers::WithinRel;

// A closed prism: the outline (anticlockwise, convex as seen from its first corner) from z = 0 to z = height.
static indexed_triangle_set prism(const std::vector<Eigen::Vector2f> &outline, float height)
{
    indexed_triangle_set out;
    const int            n = int(outline.size());
    for (const float z : { 0.f, height })
        for (const Eigen::Vector2f &p : outline)
            out.vertices.emplace_back(p.x(), p.y(), z);
    for (int i = 1; i + 1 < n; ++i) {
        out.indices.emplace_back(0, i + 1, i);
        out.indices.emplace_back(n, n + i, n + i + 1);
    }
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        out.indices.emplace_back(i, j, n + j);
        out.indices.emplace_back(i, n + j, n + i);
    }
    return out;
}

static indexed_triangle_set brick(float x, float y, float z) { return prism({ { 0.f, 0.f }, { x, 0.f }, { x, y }, { 0.f, y } }, z); }

TEST_CASE("A meshed box keeps its corners and its volume", "[Mesher]")
{
    const TetMesh mesh = mesh_solid(brick(30.f, 10.f, 5.f), 2.5);
    CHECK_THAT(mesh.volume(), WithinRel(30. * 10. * 5., 1e-6));
    for (const double x : { 0., 30. })
        for (const double y : { 0., 10. })
            for (const double z : { 0., 5. }) {
                const Vector3d corner(x, y, z);
                CHECK((mesh.vertices[nearest_vertex(mesh, corner)] - corner).norm() < 1e-6);
            }
}

TEST_CASE("A round part is meshed close to its surface", "[Mesher]")
{
    std::vector<Eigen::Vector2f> circle;
    for (int i = 0; i < 90; ++i)
        circle.emplace_back(10.f * std::cos(float(i) * float(M_PI) / 45.f), 10.f * std::sin(float(i) * float(M_PI) / 45.f));
    CHECK_THAT(mesh_solid(prism(circle, 8.f), 2.).volume(), WithinRel(M_PI * 100. * 8., 0.02));
}

TEST_CASE("Broken surfaces are refused", "[Mesher]")
{
    indexed_triangle_set surface = brick(10.f, 10.f, 10.f);
    SECTION("a missing triangle") {
        surface.indices.pop_back();
        CHECK_THROWS_AS(mesh_solid(surface, 3.), std::invalid_argument);
    }
    SECTION("nothing at all") {
        CHECK_THROWS_AS(mesh_solid({}, 3.), std::invalid_argument);
    }
    SECTION("two boxes through each other") {
        indexed_triangle_set other = brick(10.f, 10.f, 10.f);
        for (const stl_vertex &v : other.vertices)
            surface.vertices.push_back(v + stl_vertex(5.f, 5.f, 5.f));
        for (const stl_triangle_vertex_indices &f : other.indices)
            surface.indices.push_back(f + stl_triangle_vertex_indices(8, 8, 8));
        CHECK_THROWS_AS(mesh_solid(surface, 3.), std::invalid_argument);
    }
    SECTION("no mesh size") {
        CHECK_THROWS_AS(mesh_solid(surface, 0.), std::invalid_argument);
    }
}

// The whole chain from a surface to a prediction: the same bar is weaker when its layers stand across the bend.
TEST_CASE("A bar printed standing up breaks between its layers at a lower load than one printed flat", "[Mesher][Solver]")
{
    const double L = 60., side = 8., force = 10.;
    Problem      problem;
    problem.mesh     = mesh_solid(brick(float(L), float(side), float(side)), 2.5);
    problem.material = layered_test_material();
    problem.supports = { { face(0, 0.) } };
    problem.forces   = { { face(0, L), { 0., 0., -force } } };

    const Result flat    = solve(problem);
    const double I       = std::pow(side, 4) / 12.;
    const int    tip     = nearest_vertex(problem.mesh, { L, side / 2., side / 2. });
    const double bend    = force * L * L * L / (3. * problem.material.E_layer * I);
    const double shear   = force * L / (5. / 6. * problem.material.G_across * side * side);
    CHECK_THAT(flat.displacement[tip].z(), WithinRel(-(bend + shear), 0.02));
    CHECK(flat.mode == FailureMode::InLayer);

    problem.layer_normal  = Vector3d::UnitX();
    const Result standing = solve(problem);
    CHECK(standing.mode == FailureMode::BetweenLayers);
    CHECK(standing.safety_factor < 0.7 * flat.safety_factor);
}
