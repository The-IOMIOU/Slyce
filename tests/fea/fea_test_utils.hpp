// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Regular tetrahedral meshes of simple shapes, so solver tests measure the solver and not the mesher.

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

#include <Eigen/Core>

#include "fea/Solver.hpp"

namespace Fea::Test {

using Eigen::Vector3d;

// A flat triangulation stacked in `layers` layers. Node (i, k) is corner i of the base on level k (0 to 1).
struct Base
{
    std::vector<Eigen::Vector2d>    points;
    std::vector<std::array<int, 3>> triangles;
};

inline TetMesh stack(const Base &base, int layers, const std::function<Vector3d(const Eigen::Vector2d &, double)> &place)
{
    TetMesh   mesh;
    const int n = int(base.points.size());
    for (int k = 0; k <= layers; ++k)
        for (const Eigen::Vector2d &p : base.points)
            mesh.vertices.push_back(place(p, double(k) / layers));
    for (int k = 0; k < layers; ++k)
        for (std::array<int, 3> t : base.triangles) {
            // Cutting every prism in the order of its corner numbers makes neighbours agree on shared sides.
            std::sort(t.begin(), t.end());
            const int a0 = k * n + t[0], a1 = k * n + t[1], a2 = k * n + t[2];
            mesh.tets.push_back({ a0, a1, a2, a2 + n });
            mesh.tets.push_back({ a0, a1, a1 + n, a2 + n });
            mesh.tets.push_back({ a0, a0 + n, a1 + n, a2 + n });
        }
    return mesh;
}

// The unit square in nx by ny cells.
inline Base square(int nx, int ny)
{
    Base base;
    for (int j = 0; j <= ny; ++j)
        for (int i = 0; i <= nx; ++i)
            base.points.emplace_back(double(i) / nx, double(j) / ny);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            const int a = j * (nx + 1) + i;
            base.triangles.push_back({ a, a + 1, a + nx + 2 });
            base.triangles.push_back({ a, a + nx + 2, a + nx + 1 });
        }
    return base;
}

// The triangle (0,0), (1,0), (0,1) with n cells along each side.
inline Base triangle(int n)
{
    Base             base;
    std::vector<int> row(n + 2, 0);
    for (int j = 0; j <= n; ++j) {
        row[j] = int(base.points.size());
        for (int i = 0; i <= n - j; ++i)
            base.points.emplace_back(double(i) / n, double(j) / n);
    }
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n - j; ++i) {
            base.triangles.push_back({ row[j] + i, row[j] + i + 1, row[j + 1] + i });
            if (i + 1 < n - j)
                base.triangles.push_back({ row[j] + i + 1, row[j + 1] + i + 1, row[j + 1] + i });
        }
    return base;
}

// A box from the origin to `size`.
inline TetMesh box(const Vector3d &size, int nx, int ny, int nz)
{
    return stack(square(nx, ny), nz, [&size](const Eigen::Vector2d &p, double k) { return Vector3d(p.x() * size.x(), p.y() * size.y(), k * size.z()); });
}

// The flat face where coordinate `axis` equals `value`.
inline Selector face(int axis, double value)
{
    return [axis, value](const Vector3d &centre, const Vector3d &) { return std::abs(centre(axis) - value) < 1e-6; };
}

// Holds the faces at x = 0, y = 0 and z = 0 each in their own direction only: the box can still shrink sideways.
inline std::vector<Support> sliding_corner()
{
    return { { face(0, 0.), true, false, false }, { face(1, 0.), false, true, false }, { face(2, 0.), false, false, true } };
}

inline int nearest_vertex(const TetMesh &mesh, const Vector3d &p)
{
    return int(std::min_element(mesh.vertices.begin(), mesh.vertices.end(),
                   [&p](const Vector3d &a, const Vector3d &b) { return (a - p).squaredNorm() < (b - p).squaredNorm(); }) - mesh.vertices.begin());
}

// Round numbers for the tests, not a real plastic: stiffer and stronger in the layer than across.
inline Material layered_test_material()
{
    Material m;
    m.E_layer         = 3000.;
    m.E_across        = 2000.;
    m.nu_layer        = 0.35;
    m.nu_across       = 0.3;
    m.G_across        = 900.;
    m.alpha_layer     = 7e-5;
    m.alpha_across    = 9e-5;
    m.strength_layer  = 40.;
    m.strength_across = 20.;
    return m;
}

} // namespace Fea::Test
