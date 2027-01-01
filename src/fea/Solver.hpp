// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Linear static stress of one printed part (decision record 0004, build step 1).
// "Linear" means small deformation of a stiff material: right for PLA or PETG brackets, wrong for TPU.
//
// Stress at a sharp inner corner, and at the rim of a fixed or loaded area, grows without limit as the mesh gets
// finer. The safety factor there is not a real number; Result::weakest_at_support flags the common case.

#include <functional>
#include <stdexcept>
#include <vector>

#include <Eigen/Core>

#include "Material.hpp"
#include "Mesher.hpp"

namespace Fea {

// Picks surface triangles of the mesh by their centre and outward normal.
using Selector = std::function<bool(const Eigen::Vector3d &centre, const Eigen::Vector3d &normal)>;

// Holds the selected surface still, in the marked directions only.
struct Support
{
    Selector where;
    bool     x = true, y = true, z = true;
};

// A total force (N) spread evenly over the selected surface.
struct Force
{
    Selector        where;
    Eigen::Vector3d total;
};

// Gas pressure (MPa) pushing on the selected surface.
struct Pressure
{
    Selector where;
    double   pressure = 0.;
};

struct Problem
{
    TetMesh         mesh;
    Material        material;
    Eigen::Vector3d layer_normal = Eigen::Vector3d::UnitZ();

    std::vector<Support>  supports;
    std::vector<Force>    forces;
    std::vector<Pressure> pressures;
    // Force per volume (N/mm3), e.g. the part's own weight.
    Eigen::Vector3d body_force = Eigen::Vector3d::Zero();
    // Uniform temperature change (K).
    double heating = 0.;
};

struct Result
{
    // Per vertex of the mesh: movement (mm), stress (MPa), and how close it is to breaking.
    std::vector<Eigen::Vector3d> displacement;
    std::vector<Voigt>           stress;
    std::vector<Utilisation>     used;

    double max_displacement = 0.;
    // How many times the load could grow before the weakest vertex reaches its limit. Infinite without stress.
    double      safety_factor = 0.;
    FailureMode mode          = FailureMode::InLayer;
    int         weakest       = -1;
    // The weakest vertex lies on a support, where the computed stress depends on the mesh size.
    bool weakest_at_support = false;
    // False when the material has no shear strength between layers, so sliding was not checked.
    bool shear_checked = false;

    int unknowns   = 0;
    int iterations = 0;
};

struct Canceled : std::runtime_error
{
    Canceled() : std::runtime_error("The simulation was canceled") {}
};

// Called now and then while solving; return false to stop, which makes solve() throw Canceled.
using KeepGoing = std::function<bool()>;

// Throws std::invalid_argument when the set-up makes no sense (nothing selected, the part can move freely, an
// impossible material) and std::runtime_error when the solver fails. Call from one thread at a time.
Result solve(const Problem &problem, const KeepGoing &keep_going = {});

} // namespace Fea
