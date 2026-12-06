// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Toolhead collision sweep over finished G-code (decision record 0007, step 4).
//
// Replays the moves in order on a height map of the plastic laid down so far. Before each move deposits its
// own bead, the whole move is checked: at every sample along it, no plastic may stand
//   - more than `nozzle_tolerance` above the tip under the nozzle's flat tip, or
//   - above (tip + tier height - margin) anywhere under a head tier's outline.
// A clean result means no modelled head part touches modelled plastic. It is only as good as the head
// profile: parts that are not in the profile are not checked.

#include "libslic3r/NonplanarFeasibility.hpp"
#include "libslic3r/Point.hpp"

#include <cstddef>
#include <vector>

namespace Slic3r {
struct GCodeProcessorResult;

namespace Nonplanar {

// A straight move of the nozzle tip from the previous position to `to`. An extruding move lays a bead of
// `width` whose top is at the tip's height.
struct SweepMove
{
    Vec3d to { Vec3d::Zero() };
    bool  extrude { false };
    float width { 0.f };
};

struct SweepParams
{
    // Height map resolution, mm.
    double cell { 0.2 };
    // Area tracked, in machine X/Y; plastic outside it is ignored.
    Vec2d  min { 0., 0. };
    Vec2d  max { 256., 256. };
    // Radius of the flat at the nozzle tip, mm.
    double nozzle_tip_radius { 0.4 };
    // Plastic may stand this far above the tip under the nozzle flat: a neighbouring bead on a slope is
    // slightly higher, and the flat smooths it. More than this is the nozzle ploughing into the part.
    double nozzle_tolerance { 0.25 };
    // Stop recording after this many collisions.
    size_t max_reports { 20 };
};

struct Collision
{
    size_t move_index { 0 };
    // Tip position where it happens.
    Vec3d  tip { Vec3d::Zero() };
    // Index into HeadProfile::tiers, or -1 for the nozzle itself.
    int    tier { -1 };
    // Where the offending plastic is and how high it stands.
    Vec2d  at { Vec2d::Zero() };
    double plastic_top { 0. };
    // How far it reaches into the head part (or above the nozzle's tolerance), mm.
    double depth { 0. };
};

struct SweepResult
{
    std::vector<Collision> collisions;
    size_t                 moves_checked { 0 };
    bool ok() const { return collisions.empty(); }
};

// The head used for the sweep on a Bambu X1/P1-series printer: the measured silicone sock, plus the rest of
// the head as Bambu's presets describe it for printing by object: nothing below `nozzle_height` above the
// tip outside the 2 mm nozzle cone, and the whole head above it within `clearance_radius` of the nozzle.
// The P1S presets give nozzle_height 4.2 mm and clearance radius 68 mm.
HeadProfile sweep_head_bambu_x1_p1(double nozzle_height, double clearance_radius);

SweepResult sweep(const std::vector<SweepMove> &moves, const Vec3d &start, const HeadProfile &head, const SweepParams &params = {});

// The moves of processed G-code, arcs already split into straight segments by the processor.
std::vector<SweepMove> moves_from_gcode(const GCodeProcessorResult &result);

} // namespace Nonplanar
} // namespace Slic3r
