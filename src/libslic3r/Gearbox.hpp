// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
//
// A printable gearbox for a given ratio and motor (decision 0023): the stages, where the shafts go, the gears,
// an enclosure that fits them, and a torque estimate for the physics page.
#pragma once

#include <string>
#include <vector>

#include <admesh/stl.h>

#include "BoundingBox.hpp"
#include "Gears.hpp"
#include "Point.hpp"

namespace Slic3r::Gears {

// The motor as a straight torque-speed line (a brushed DC motor at a fixed voltage). The user types the values
// from the motor's data sheet or a measurement.
struct MotorSpec
{
    double stall_torque_nm = 0.05;
    double no_load_rpm     = 300.0;
};

struct GearboxRequest
{
    double    ratio              = 10.0; // output turns once per `ratio` motor turns (> 1 slows down)
    double    module             = 1.0;
    double    face_width         = 6.0;
    double    max_stage_ratio    = 5.0;
    int       min_teeth          = 10;
    int       max_teeth          = 80;
    double    pressure_angle_deg = 20.0;
    GearStyle style              = GearStyle::Herringbone;
    double    helix_angle_deg    = 20.0;
    double    backlash           = 0.15;

    // Shafts. The motor pinion is pressed on the motor's shaft. The middle shafts are fixed pins (pressed into
    // floor and lid) with the gears turning on them. The output shaft turns in the floor and lid, with its gear
    // pressed on.
    Bore               motor_bore;                 // default: round, press fit
    double             motor_hole_diameter  = 0.0; // hole in the floor for the motor shaft or boss; 0 = shaft + 1 mm
    std::vector<Vec2d> motor_screws;               // screw positions around the motor shaft, mm
    double             motor_screw_diameter = 3.2;
    double             shaft_diameter       = 3.0;
    double             fit_press            = 0.1; // 0021 fit values
    double             fit_free             = 0.3;
    double             hub_wall             = 1.6; // wall around a shaft in hubs and spacers
    double             layer_gap            = 0.6; // axial gap between stacked stages
    double             axial_clearance      = 0.25;

    // Enclosure
    double wall                = 2.0;
    double floor_thickness     = 2.4;
    double wall_clearance      = 1.0; // gear tips to the inside of the lid's lip
    double lip_height          = 2.0;
    double lip_thickness       = 1.2;
    double lip_clearance       = 0.2;
    double flange              = 6.0; // floor flange outside the walls, with mounting holes; 0 = none
    double mount_hole_diameter = 3.2;
    double grid                = 0.0; // > 0: shaft centres land on this grid, e.g. 8 mm for LEGO Technic holes

    // Torque estimate
    MotorSpec motor;
    double    efficiency_per_stage = 0.9;  // Slyce default, not a sourced value (0023)
    double    bending_strength_mpa = 65.0; // Bambu PLA Tough+ X-Y, TDS V3.0
};

struct GearboxStage
{
    GearPair pair;
    int      driver_shaft = 0;
    int      driven_shaft = 1;
    int      layer        = 0;
};

struct GearboxPart
{
    enum class Kind { MotorPinion, CompoundGear, OutputGear, Spacer, Base, Lid };
    Kind                 kind;
    int                  shaft = -1;   // for gears and spacers
    indexed_triangle_set mesh;         // print orientation, standing on z = 0
    Transform3d          assembled;    // print orientation -> place in the gearbox (floor's underside at z = 0)
};

struct StageTorque
{
    double driver_torque_nm       = 0; // on the driving shaft with the motor stalled
    double pinion_lewis_y         = 0;
    double gear_lewis_y           = 0;
    double break_force_n          = 0; // tooth force at which the weaker gear's tooth bends to the strength
    double break_output_torque_nm = 0; // the output torque at which that happens
};

struct TorqueReport
{
    double                   ratio                   = 0;
    double                   efficiency              = 0; // whole train
    double                   output_no_load_rpm      = 0;
    double                   output_stall_torque_nm  = 0;
    double                   output_peak_power_torque_nm = 0; // motor at half speed
    double                   output_peak_power_rpm   = 0;
    double                   output_peak_power_w     = 0;
    std::vector<StageTorque> stages;
    double                   break_output_torque_nm  = 0; // the weakest tooth
    int                      weakest_stage           = -1;
    // break / stall. Above 1 the teeth outlast a stalled motor in a short load. PLA gears that run for long tend
    // to fail by heat (0023), which this does not model.
    double                   safety_factor           = 0;
};

enum class GearboxProblem { None, BadRequest, NoTeethCombination, NoLayout, ShaftTooBigForPinion };

struct GearboxDesign
{
    GearboxProblem            problem = GearboxProblem::BadRequest;
    std::vector<GearboxStage> stages;
    std::vector<Vec2d>        shafts;        // shaft 0 = motor, last = output
    double                    ratio = 0;     // achieved
    BoundingBoxf              inner;         // inside of the walls
    double                    inner_height = 0;
    std::vector<GearboxPart>  parts;
    TorqueReport              torque;
    bool ok() const { return problem == GearboxProblem::None; }
};

GearboxDesign design_gearbox(const GearboxRequest &request);

// The torque estimate on its own, for any chain of pairs where each pair's driven gear turns the next pinion.
TorqueReport estimate_torque(const std::vector<GearPair> &stages, const MotorSpec &motor, double efficiency_per_stage,
                             double bending_strength_mpa);

} // namespace Slic3r::Gears
