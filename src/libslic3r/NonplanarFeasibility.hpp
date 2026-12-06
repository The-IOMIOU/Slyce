// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Slope feasibility for non-planar layers on a 3-axis printer (decision record 0007).
//
// A non-planar layer follows a sloped top surface with the nozzle held vertical. While the nozzle tip sits on
// a surface of slope a rising along the horizontal unit direction u, the plastic under any head point p
// (horizontal offset from the nozzle axis) is tan(a) * (p . u) above the tip. A head part whose underside is
// h above the tip clears it when tan(a) * max(p . u) <= h - margin, the maximum taken over that part's
// outline. Each part is one tier of the head profile; the steepest followable slope in direction u is the
// lowest limit over all tiers.
//
// This is a local check against the facet's own plane. Curved or concave surfaces can still reach the head
// within its footprint, so the G-code collision sweep (0007, step 4) remains the final check.

#include "libslic3r/Point.hpp"

#include <admesh/stl.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Slic3r {
namespace Nonplanar {

// One part of the head near the nozzle: its underside height above the nozzle tip and its outline seen from
// above, relative to the nozzle axis, in machine X/Y (mm). The outline must be convex or be read as its hull:
// only its farthest point along each direction counts.
struct HeadTier
{
    double             height { 0. };
    std::vector<Vec2d> outline;
};

struct HeadProfile
{
    std::vector<HeadTier> tiers;
    // Air kept between any head part and the plastic.
    double                margin { 0.5 };

    // The stock X1/P1-series hotend with its silicone sock, as measured from photos in 0007: the sock's flat
    // bottom face is 2.0 mm above the tip (2.0-2.6 measured; the lower value is used) and reaches 5.3 mm from
    // the axis along X and 7.2 mm along Y. Modelled as a rectangle, which is conservative at the corners where
    // the real sock is bevelled. Parts higher up (the sock's sides, the heatsink) were measured and allow
    // steeper slopes, so they are left out; the cover and the part-cooling duct are not measured yet.
    static HeadProfile bambu_x1_p1_stock_sock();
};

enum class SurfaceClass : uint8_t {
    // Faces down or sideways (overhangs, the bottom, vertical walls): not a top surface a layer could follow.
    NotTopSurface,
    // Within flat_slope_deg of horizontal: planar layers already match it.
    Flat,
    // A top surface the nozzle can follow without the head touching it.
    Followable,
    // A top surface steeper than the head allows in its uphill direction.
    TooSteep,
};

struct AnalysisParams
{
    double flat_slope_deg   { 1. };
    // Slopes closer to vertical than this count as walls.
    double wall_slope_deg   { 89. };
    // Used only for the stair-step width reported per facet.
    double layer_height     { 0.2 };
};

struct FacetInfo
{
    SurfaceClass cls { SurfaceClass::NotTopSurface };
    // Slope from horizontal, degrees.
    float        slope_deg { 0.f };
    // Steepest slope the head can follow in this facet's uphill direction, degrees; 0 when not a top surface.
    float        limit_deg { 0.f };
    // Width of the stair-step a planar layer leaves on this slope: layer_height / tan(slope); 0 when flat or a wall.
    float        step_width { 0.f };
};

struct Report
{
    std::vector<FacetInfo> facets;
    // Facet area per SurfaceClass, mm^2, indexed by the enum value.
    std::array<double, 4>  area {};

    double area_of(SurfaceClass c) const { return area[size_t(c)]; }
};

// Steepest followable slope (radians) for a surface rising along the horizontal direction `uphill`
// (need not be normalised; a zero vector gives the most restrictive direction).
double max_followable_slope(const HeadProfile &head, const Vec2d &uphill);

// Classify every facet of a mesh already placed in machine coordinates (Z up, as on the bed).
Report analyse(const indexed_triangle_set &its, const HeadProfile &head, const AnalysisParams &params = {});

} // namespace Nonplanar
} // namespace Slic3r
