// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Mesher.hpp"

#include <cmath>
#include <map>
#include <stdexcept>

#include <CGAL/Exact_predicates_inexact_constructions_kernel.h>
#include <CGAL/Mesh_complex_3_in_triangulation_3.h>
#include <CGAL/Mesh_criteria_3.h>
#include <CGAL/Mesh_polyhedron_3.h>
#include <CGAL/Mesh_triangulation_3.h>
#include <CGAL/Polygon_mesh_processing/orient_polygon_soup.h>
#include <CGAL/Polygon_mesh_processing/orientation.h>
#include <CGAL/Polygon_mesh_processing/polygon_soup_to_polygon_mesh.h>
#include <CGAL/Polygon_mesh_processing/repair_polygon_soup.h>
#include <CGAL/Polygon_mesh_processing/self_intersections.h>
#include <CGAL/Polyhedral_mesh_domain_with_features_3.h>
#include <CGAL/boost/graph/helpers.h>
#include <CGAL/make_mesh_3.h>

namespace Fea {

namespace {

using Kernel     = CGAL::Exact_predicates_inexact_constructions_kernel;
using Polyhedron = CGAL::Mesh_polyhedron_3<Kernel>::type;
using Domain     = CGAL::Polyhedral_mesh_domain_with_features_3<Kernel>;
using Tr         = CGAL::Mesh_triangulation_3<Domain>::type;
using C3t3       = CGAL::Mesh_complex_3_in_triangulation_3<Tr, Domain::Corner_index, Domain::Curve_index>;
using Criteria   = CGAL::Mesh_criteria_3<Tr>;
namespace PMP    = CGAL::Polygon_mesh_processing;
namespace params = CGAL::parameters;

} // namespace

double TetMesh::volume() const
{
    double sum = 0.;
    for (const std::array<int, 4> &t : tets) {
        const Eigen::Vector3d &o = vertices[t[0]];
        sum += std::abs((vertices[t[1]] - o).cross(vertices[t[2]] - o).dot(vertices[t[3]] - o)) / 6.;
    }
    return sum;
}

TetMesh mesh_solid(const indexed_triangle_set &surface, double edge_length)
{
    if (!(edge_length > 0.))
        throw std::invalid_argument("The mesh size must be above zero");

    std::vector<Kernel::Point_3>          points;
    std::vector<std::vector<std::size_t>> faces;
    points.reserve(surface.vertices.size());
    faces.reserve(surface.indices.size());
    for (const stl_vertex &v : surface.vertices)
        points.emplace_back(v.x(), v.y(), v.z());
    for (const stl_triangle_vertex_indices &f : surface.indices)
        faces.push_back({ std::size_t(f[0]), std::size_t(f[1]), std::size_t(f[2]) });

    PMP::repair_polygon_soup(points, faces);
    Polyhedron poly;
    if (faces.empty() || !PMP::orient_polygon_soup(points, faces) || !PMP::is_polygon_soup_a_polygon_mesh(faces))
        throw std::invalid_argument("The part's surface is broken; repair the model first");
    PMP::polygon_soup_to_polygon_mesh(points, faces, poly);
    if (!CGAL::is_closed(poly))
        throw std::invalid_argument("The part's surface has holes; repair the model first");
    if (PMP::does_self_intersect(poly))
        throw std::invalid_argument("The part's surface crosses itself; repair the model first");

    Domain domain(poly);
    domain.detect_features();
    const Criteria criteria(params::edge_size(edge_length)
                                .facet_angle(25.)
                                .facet_size(edge_length)
                                .facet_distance(0.1 * edge_length)
                                .cell_radius_edge_ratio(2.)
                                .cell_size(edge_length));
    const C3t3 c3t3 = CGAL::make_mesh_3<C3t3>(domain, criteria);
    if (c3t3.number_of_cells_in_complex() == 0)
        throw std::runtime_error("The part could not be meshed; try a smaller mesh size");

    TetMesh                          out;
    std::map<Tr::Vertex_handle, int> ids;
    for (auto cell = c3t3.cells_in_complex_begin(); cell != c3t3.cells_in_complex_end(); ++cell) {
        std::array<int, 4> tet;
        for (int i = 0; i < 4; ++i) {
            const auto [it, added] = ids.try_emplace(cell->vertex(i), int(out.vertices.size()));
            if (added) {
                const auto &p = cell->vertex(i)->point();
                out.vertices.emplace_back(CGAL::to_double(p.x()), CGAL::to_double(p.y()), CGAL::to_double(p.z()));
            }
            tet[i] = it->second;
        }
        out.tets.push_back(tet);
    }
    return out;
}

} // namespace Fea
