// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Material of a printed part (decision record 0004): the same in every direction within a layer, different across
// layers ("transversely isotropic", with the layer normal as the special axis).
// Units are mm, N and MPa (N/mm2) everywhere in Fea.
//
// This file holds no material data. Values come from the caller, who must know where they were measured.

#include <algorithm>
#include <optional>

#include <Eigen/Core>

namespace Fea {

// Stress or strain as a vector: xx, yy, zz, yz, xz, xy. Shear strains are engineering strains (twice the tensor's).
using Voigt   = Eigen::Matrix<double, 6, 1>;
using Matrix6 = Eigen::Matrix<double, 6, 6>;

struct Material
{
    // Stiffness within the layer, and across layers (MPa).
    double E_layer  = 0.;
    double E_across = 0.;
    // Pulled within the layer: how much it narrows within the layer, and across layers.
    double nu_layer  = 0.;
    double nu_across = 0.;
    // Shear stiffness between layers (MPa).
    double G_across = 0.;
    // Thermal expansion (1/K).
    double alpha_layer  = 0.;
    double alpha_across = 0.;

    // Tensile strength within the layer and across layers (MPa).
    double strength_layer  = 0.;
    double strength_across = 0.;
    // Shear strength between layers (MPa). Data sheets rarely give it. Without it sliding between layers is not
    // checked, and Result::shear_checked says so.
    std::optional<double> shear_strength_across;

    // The same in all directions.
    static Material isotropic(double E, double nu, double strength, double alpha = 0.);

    // Throws std::invalid_argument when the constants are missing or describe no real material.
    void validate() const;
};

// Stress = stiffness * strain in the part's axes. `layer_normal` is the direction the layers are stacked in.
Matrix6 stiffness(const Material &material, const Eigen::Vector3d &layer_normal);

// Free strain per kelvin in the part's axes.
Voigt thermal_expansion(const Material &material, const Eigen::Vector3d &layer_normal);

enum class FailureMode {
    InLayer,       // cracks across the lines of a layer
    BetweenLayers, // layers come apart
};

// How close a stress is to breaking the material: 1 is at the limit.
//  - In the layer: the largest tension within the layer plane against strength_layer.
//  - Between layers: tension across the layers and sliding between them, combined as the sum of squares
//    (the quadratic delamination criterion); compression across layers does not open them.
// Crushing and buckling are not covered.
struct Utilisation
{
    double in_layer       = 0.;
    double between_layers = 0.;

    double      value() const { return std::max(in_layer, between_layers); }
    FailureMode mode() const { return between_layers > in_layer ? FailureMode::BetweenLayers : FailureMode::InLayer; }
};
Utilisation utilisation(const Material &material, const Eigen::Vector3d &layer_normal, const Voigt &stress);

} // namespace Fea
