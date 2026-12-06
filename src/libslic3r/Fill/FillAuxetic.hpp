// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#ifndef slic3r_FillAuxetic_hpp_
#define slic3r_FillAuxetic_hpp_

// Auxetic infill (decision record 0020): a re-entrant ("bow-tie") honeycomb, the same in every layer, so
// it forms vertical cell walls. Pressed from the side, the bow-tie cells fold inward instead of bulging
// out (a negative Poisson's ratio), which spreads a load and suits soft TPU parts such as shoe soles.
//
// Geometry of one cell, in units of a (half the horizontal period):
//   inclined struts at 30 degrees, length l = a / cos 30;
//   vertical struts of length h = 2 l;
//   rows of zig-zags with amplitude b = a tan 30, stacked every H = h - b.

#include "FillBase.hpp"
#include "libslic3r/ExPolygon.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/Polyline.hpp"

#include <utility>

namespace Slic3r {

struct AuxeticCell
{
    double a { 0. }; // half the horizontal period, mm
    double b { 0. }; // zig-zag amplitude, mm
    double H { 0. }; // vertical distance between zig-zag rows, mm
};

// The cell that gives `density` (0..1, the share of the area covered by lines) with lines `line_spacing`
// mm apart.
AuxeticCell auxetic_cell(double line_spacing, double density);
// The density a cell gives with lines of the given spacing.
double auxetic_density(const AuxeticCell &cell, double line_spacing);
// The raw pattern over a box, in the pattern's own frame (no rotation, no clipping).
Polylines auxetic_pattern(const AuxeticCell &cell, const Point &min, const Point &max);

class FillAuxetic : public Fill
{
public:
    ~FillAuxetic() override {}
    bool is_self_crossing() override { return false; }
    bool aligned_to_origin() const override { return true; }

protected:
    Fill *clone() const override { return new FillAuxetic(*this); }
    void  _fill_surface_single(const FillParams &params, unsigned int thickness_layers, const std::pair<float, Point> &direction,
                               ExPolygon expolygon, Polylines &polylines_out) override;
    // The same in every layer, so the cells stack into walls.
    float _layer_angle(size_t /*idx*/) const override { return 0.f; }
};

} // namespace Slic3r

#endif // slic3r_FillAuxetic_hpp_
