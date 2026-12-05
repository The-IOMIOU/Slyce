// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "libslic3r/NonplanarFeasibility.hpp"

#include <admesh/stl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace Slic3r {
namespace Nonplanar {

namespace {

constexpr double kPi = 3.14159265358979323846;

double deg2rad(double d) { return d * kPi / 180.; }
double rad2deg(double r) { return r * 180. / kPi; }

// Farthest reach of an outline along the unit direction u (its support function); 0 for an empty outline.
double reach(const std::vector<Vec2d> &outline, const Vec2d &u)
{
    double best = 0.;
    for (const Vec2d &p : outline)
        best = std::max(best, p.dot(u));
    return best;
}

double limit_along(const HeadProfile &head, const Vec2d &u)
{
    double limit = kPi / 2.;
    for (const HeadTier &tier : head.tiers) {
        const double clearance = tier.height - head.margin;
        if (clearance <= 0.)
            return 0.;
        const double r = reach(tier.outline, u);
        if (r > 0.)
            limit = std::min(limit, std::atan2(clearance, r));
    }
    return limit;
}

} // namespace

HeadProfile HeadProfile::bambu_x1_p1_stock_sock()
{
    HeadProfile head;
    HeadTier    sock_face;
    sock_face.height  = 2.0;
    sock_face.outline = { Vec2d(-5.3, -7.2), Vec2d(5.3, -7.2), Vec2d(5.3, 7.2), Vec2d(-5.3, 7.2) };
    head.tiers.push_back(std::move(sock_face));
    head.margin = 0.5;
    return head;
}

double max_followable_slope(const HeadProfile &head, const Vec2d &uphill)
{
    const double len = uphill.norm();
    if (len > 1e-12)
        return limit_along(head, uphill / len);
    // No uphill direction: report the most restrictive one, sampled every degree.
    double limit = kPi / 2.;
    for (int i = 0; i < 360; ++i) {
        const double t = deg2rad(double(i));
        limit = std::min(limit, limit_along(head, Vec2d(std::cos(t), std::sin(t))));
    }
    return limit;
}

Report analyse(const indexed_triangle_set &its, const HeadProfile &head, const AnalysisParams &params)
{
    Report report;
    report.facets.resize(its.indices.size());

    const double flat_cos = std::cos(deg2rad(params.flat_slope_deg));
    const double wall_cos = std::cos(deg2rad(params.wall_slope_deg));

    for (size_t i = 0; i < its.indices.size(); ++i) {
        const auto  &idx = its.indices[i];
        const Vec3d  a   = its.vertices[idx(0)].cast<double>();
        const Vec3d  b   = its.vertices[idx(1)].cast<double>();
        const Vec3d  c   = its.vertices[idx(2)].cast<double>();
        const Vec3d  n   = (b - a).cross(c - a);
        const double twice_area = n.norm();
        FacetInfo   &info = report.facets[i];
        if (twice_area <= 0. || ! std::isfinite(twice_area)) {
            info.cls = SurfaceClass::NotTopSurface;
            continue;
        }
        const Vec3d  nn    = n / twice_area;
        const double slope = std::acos(std::clamp(nn.z(), -1., 1.));
        info.slope_deg     = float(rad2deg(slope));

        if (nn.z() <= wall_cos) {
            info.cls = SurfaceClass::NotTopSurface;
        } else if (nn.z() >= flat_cos) {
            info.cls = SurfaceClass::Flat;
        } else {
            // A plane with normal n rises fastest along -(n.x, n.y).
            const Vec2d  uphill(-nn.x(), -nn.y());
            const double limit = max_followable_slope(head, uphill);
            info.limit_deg     = float(rad2deg(limit));
            info.step_width    = float(params.layer_height / std::tan(slope));
            info.cls           = slope <= limit ? SurfaceClass::Followable : SurfaceClass::TooSteep;
        }
        report.area[size_t(info.cls)] += 0.5 * twice_area;
    }
    return report;
}

} // namespace Nonplanar
} // namespace Slic3r
