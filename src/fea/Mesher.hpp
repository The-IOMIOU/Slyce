// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <array>
#include <vector>

#include <Eigen/Core>

#include <admesh/stl.h>

namespace Fea {

// A solid as tetrahedra, in mm.
struct TetMesh
{
    std::vector<Eigen::Vector3d>    vertices;
    std::vector<std::array<int, 4>> tets;

    double volume() const;
};

// Fills a closed surface with tetrahedra of about `edge_length` mm, keeping its sharp edges. Thin walls need an
// edge length of about their thickness or less. The surface is followed to within a tenth of the edge length.
// Throws std::invalid_argument if the surface is not closed or crosses itself, std::runtime_error if meshing fails.
TetMesh mesh_solid(const indexed_triangle_set &surface, double edge_length);

} // namespace Fea
