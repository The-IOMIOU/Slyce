// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Material.hpp"

#include <cmath>
#include <stdexcept>

#include <Eigen/Cholesky>
#include <Eigen/Geometry>
#include <Eigen/LU>

namespace Fea {

using Eigen::Matrix3d;
using Eigen::Vector3d;

namespace {

Matrix3d to_tensor(const Voigt &v, double shear_factor)
{
    Matrix3d t;
    t << v(0), shear_factor * v(5), shear_factor * v(4),
         shear_factor * v(5), v(1), shear_factor * v(3),
         shear_factor * v(4), shear_factor * v(3), v(2);
    return t;
}

// Rows are the layer's own axes: two in the layer plane, then the layer normal.
Matrix3d layer_axes(const Vector3d &layer_normal)
{
    if (!(layer_normal.norm() > 0.))
        throw std::invalid_argument("The layer direction has no length");
    const Vector3d n = layer_normal.normalized();
    const Vector3d a = n.unitOrthogonal();
    Matrix3d       axes;
    axes << a.transpose(), n.cross(a).transpose(), n.transpose();
    return axes;
}

Matrix6 compliance(const Material &m)
{
    Matrix6 s = Matrix6::Zero();
    s(0, 0) = s(1, 1) = 1. / m.E_layer;
    s(2, 2)           = 1. / m.E_across;
    s(0, 1) = s(1, 0) = -m.nu_layer / m.E_layer;
    s(0, 2) = s(2, 0) = s(1, 2) = s(2, 1) = -m.nu_across / m.E_layer;
    s(3, 3) = s(4, 4) = 1. / m.G_across;
    s(5, 5)           = 2. * (1. + m.nu_layer) / m.E_layer;
    return s;
}

} // namespace

Material Material::isotropic(double E, double nu, double strength, double alpha)
{
    Material m;
    m.E_layer = m.E_across = E;
    m.nu_layer = m.nu_across = nu;
    m.G_across    = E / (2. * (1. + nu));
    m.alpha_layer = m.alpha_across = alpha;
    m.strength_layer = m.strength_across = strength;
    return m;
}

void Material::validate() const
{
    if (!(E_layer > 0. && E_across > 0. && G_across > 0.))
        throw std::invalid_argument("The material needs a stiffness above zero in every direction");
    if (!(strength_layer > 0. && strength_across > 0.) || (shear_strength_across && !(*shear_strength_across > 0.)))
        throw std::invalid_argument("The material needs strengths above zero");
    // A real material takes energy to deform in any way, so its compliance matrix is positive definite.
    if (Eigen::LLT<Matrix6>(compliance(*this)).info() != Eigen::Success || !(nu_layer > -1.))
        throw std::invalid_argument("The material's stiffness and Poisson's ratios contradict each other");
}

Matrix6 stiffness(const Material &material, const Vector3d &layer_normal)
{
    const Matrix3d axes = layer_axes(layer_normal);
    // Columns: the strain the layer sees, in its own axes, for each unit strain of the part.
    Matrix6 to_layer;
    for (int i = 0; i < 6; ++i) {
        const Matrix3d e = axes * to_tensor(Voigt::Unit(i), 0.5) * axes.transpose();
        to_layer.col(i) << e(0, 0), e(1, 1), e(2, 2), 2. * e(1, 2), 2. * e(0, 2), 2. * e(0, 1);
    }
    return to_layer.transpose() * compliance(material).inverse() * to_layer;
}

Voigt thermal_expansion(const Material &material, const Vector3d &layer_normal)
{
    const Matrix3d axes = layer_axes(layer_normal);
    const Matrix3d e    = axes.transpose() * Vector3d(material.alpha_layer, material.alpha_layer, material.alpha_across).asDiagonal() * axes;
    Voigt          out;
    out << e(0, 0), e(1, 1), e(2, 2), 2. * e(1, 2), 2. * e(0, 2), 2. * e(0, 1);
    return out;
}

Utilisation utilisation(const Material &material, const Vector3d &layer_normal, const Voigt &stress)
{
    const Matrix3d axes = layer_axes(layer_normal);
    const Matrix3d s    = axes * to_tensor(stress, 1.) * axes.transpose();

    // Largest principal stress within the layer plane.
    const double tension = 0.5 * (s(0, 0) + s(1, 1)) + std::hypot(0.5 * (s(0, 0) - s(1, 1)), s(0, 1));
    const double opening = std::max(0., s(2, 2)) / material.strength_across;
    const double sliding = material.shear_strength_across ? std::hypot(s(0, 2), s(1, 2)) / *material.shear_strength_across : 0.;
    return { std::max(0., tension) / material.strength_layer, std::hypot(opening, sliding) };
}

} // namespace Fea
