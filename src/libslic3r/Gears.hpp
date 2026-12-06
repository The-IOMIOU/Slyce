// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
//
// Involute gears made for printing (decision 0023).
// The tooth is generated the way a hob cuts it: a rack cutter (ISO 53 profile, rounded tip) rolls along the
// pitch circle and is subtracted from the blank. That gives the true root fillet, and the true undercut when
// the profile shift is too small, instead of an approximated root.
// Lengths are in mm, angles in degrees at the interface and radians inside.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <admesh/stl.h>

#include "ExPolygon.hpp"
#include "Point.hpp"
#include "Polygon.hpp"

namespace Slic3r::Gears {

enum class GearStyle { Spur, Helical, Herringbone };

enum class BoreType { None, Round, DFlat, CrossAxle };

// The hole for the shaft. The hole's diameter is shaft_diameter + fit_clearance, with the clearance taken from
// the 0021 fit setting (press ~0.1, snug ~0.15, slip ~0.2, free ~0.3 mm), because printed holes come out small.
struct Bore
{
    BoreType type           = BoreType::Round;
    double   shaft_diameter = 3.0;
    double   fit_clearance  = 0.1;
    // Crush ribs: small ribs standing rib_height into the hole that the shaft squeezes flat. They make a press fit
    // forgiving of the printer's hole size. Use them with a looser fit_clearance (about 0.3).
    int      crush_ribs     = 0;
    double   rib_height     = 0.25;
    // DFlat: how far the flat cuts in from the round, measured on the shaft.
    double   flat_depth     = 0.5;
    // CrossAxle: arm width of the cross. 1.8 mm matches a LEGO Technic axle as measured by the community (0023).
    double   cross_arm      = 1.8;
};

struct GearSpec
{
    int       teeth              = 20;
    double    module             = 1.0;  // transverse module
    double    pressure_angle_deg = 20.0;
    double    profile_shift      = 0.0;  // x, in modules
    double    backlash           = 0.15; // tooth thinning at the pitch circle, for this gear alone
    double    addendum           = 1.0;  // x module (ISO 53)
    double    dedendum           = 1.25; // x module (ISO 53)
    double    tip_fillet         = 0.38; // cutter tip radius x module (ISO 53 profile A)
    double    tip_reduction      = 0.0;  // mm cut off the tip radius, to keep tip clearance at a set centre distance
    double    face_width         = 6.0;
    GearStyle style              = GearStyle::Herringbone;
    double    helix_angle_deg    = 20.0; // the mating gear uses the opposite sign
    Bore      bore;
};

struct GearRadii
{
    double pitch = 0, base = 0, tip = 0, root = 0;
};

double involute(double alpha);
double inverse_involute(double inv_alpha);

// The smallest profile shift that avoids undercut by the rack: x_min = 1 - z sin^2(alpha) / 2 (KHK).
double min_profile_shift(int teeth, double pressure_angle_deg);

// Radii after shift and tip handling. The tip radius is lowered when the tooth would otherwise end in a point,
// so that the top land stays at least 0.2 module wide.
GearRadii gear_radii(const GearSpec &spec);

// Tooth thickness (arc) on a circle of radius r, for r between the base and tip circles. Negative = pointed.
double tooth_thickness_at(const GearSpec &spec, double r);

// The gear's outline (scaled coordinates, centred on the origin, first tooth centred on +X) with the bore as a
// hole. This is what the Design workspace uses as a sketch profile.
ExPolygon gear_section(const GearSpec &spec);

// The bore on its own, as a hole polygon (counter-clockwise; the caller reverses it when used as a hole).
// Empty for BoreType::None.
Polygon bore_polygon(const Bore &bore);

// A closed mesh of the gear standing on z = 0. Helical and herringbone gears twist the teeth along z; the bore
// stays straight.
indexed_triangle_set gear_mesh(const GearSpec &spec);

// Extrude a section from z = 0 to height. The contour is rotated by twist(z) radians; holes stay straight.
// slices > 1 for twisted extrusions. Used for gears and for the gearbox enclosure.
indexed_triangle_set extrude_section(const ExPolygon &section, double height, const std::function<double(double)> &twist = {},
                                     int slices = 1);

// --- Pairs ------------------------------------------------------------------------------------------------

struct GearPair
{
    GearSpec pinion; // the driving gear
    GearSpec gear;   // the driven gear
    double   center_distance        = 0;
    double   working_pressure_angle = 0; // radians
    double   contact_ratio          = 0;
    double   ratio() const { return double(gear.teeth) / double(pinion.teeth); }
};

// Centre distance at which two shifted gears mesh without backlash (the backlash comes from tooth thinning):
// inv(alpha_w) = 2 tan(alpha) (x1 + x2) / (z1 + z2) + inv(alpha);  a = (z1 + z2) m / 2 * cos(alpha) / cos(alpha_w).
double working_pressure_angle(int z1, int z2, double x_sum, double pressure_angle_deg);
double center_distance(int z1, int z2, double module, double x_sum, double pressure_angle_deg);

// The total shift x1 + x2 that makes the pair mesh at exactly `center` mm. nullopt if no shift can.
std::optional<double> shift_sum_for_center(int z1, int z2, double module, double center, double pressure_angle_deg);

// Builds a meshing pair from two specs that share module and pressure angle.
//  center <= 0: the pinion gets the shift it needs against undercut and the gear the opposite (V-zero), so the
//               centre distance stays m (z1 + z2) / 2 when the gear can take it.
//  center  > 0: the total shift is solved for that distance and split so that neither gear undercuts.
// Tips are cut back to keep 0.25 module clearance at the other gear's root. The helix of `gear` is set opposite
// to the pinion's. nullopt if the pair can't mesh well: undercut, shift outside [-0.5, 1.0] per gear, or contact
// ratio below 1.1.
std::optional<GearPair> make_pair(GearSpec pinion, GearSpec gear, double center = 0);

// "Give a ratio and the centres": every pair (module from `modules`, teeth in [min_teeth, max_teeth]) that
// meshes at exactly `center` mm with a ratio within max_ratio_error (relative) of `ratio`. Best first: smallest
// ratio error, then the larger module (stronger teeth), then fewer teeth.
struct PairRequest
{
    double              ratio           = 2.0;
    double              center          = 30.0;
    std::vector<double> modules         = {0.8, 1.0, 1.25, 1.5, 2.0, 2.5, 3.0};
    int                 min_teeth       = 8;
    int                 max_teeth       = 200;
    double              max_ratio_error = 0.03;
    GearSpec            base; // style, backlash, face width, bore etc. for both gears
};
std::vector<GearPair> pairs_for_ratio_and_center(const PairRequest &request, size_t max_results = 10);

// --- Strength ----------------------------------------------------------------------------------------------

// Lewis form factor Y of the generated tooth, load at the tip: the root section that minimises t^2 / (6 l m).
// Computed on the transverse section, which is conservative for helical teeth.
double lewis_form_factor(const GearSpec &spec);

// Tangential force at the pitch circle (N) that bends a tooth to `bending_strength_mpa` (Lewis:
// sigma = F / (b m Y)). Use the filament's X-Y bending strength: gears print flat, so teeth bend in X-Y.
double tooth_break_force(const GearSpec &spec, double bending_strength_mpa);

} // namespace Slic3r::Gears
