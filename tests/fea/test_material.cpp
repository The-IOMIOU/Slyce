// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <stdexcept>

#include <Eigen/LU>

#include "fea/Material.hpp"

#include "fea_test_utils.hpp"

using namespace Fea;
using namespace Fea::Test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE("A material equal in all directions has the textbook stiffness whatever the layer direction", "[Material]")
{
    const double   E = 2000., nu = 0.3;
    const Vector3d normal = GENERATE(Vector3d(0., 0., 1.), Vector3d(1., 0., 0.), Vector3d(1., 2., 3.));
    const double   lambda = E * nu / ((1. + nu) * (1. - 2. * nu)), mu = E / (2. * (1. + nu));
    Matrix6        expected = Matrix6::Zero();
    expected.topLeftCorner<3, 3>().setConstant(lambda);
    for (int i = 0; i < 6; ++i)
        expected(i, i) += i < 3 ? 2. * mu : mu;
    CHECK_THAT((stiffness(Material::isotropic(E, nu, 30.), normal) - expected).norm(), WithinAbs(0., 1e-8 * expected.norm()));
}

// Lekhnitskii's formula for the stiffness along a line at an angle to the layers' normal.
TEST_CASE("Stiffness along a tilted direction follows the formula for layered materials", "[Material]")
{
    const double   degrees = GENERATE(0., 30., 45., 60., 90.);
    const double   c       = std::cos(degrees * M_PI / 180.), s = std::sin(degrees * M_PI / 180.);
    const Material m       = layered_test_material();
    const double   expected = 1. / (c * c * c * c / m.E_across + s * s * s * s / m.E_layer + c * c * s * s * (1. / m.G_across - 2. * m.nu_across / m.E_layer));
    const Matrix6  compliance = stiffness(m, Vector3d(c, 0., s)).inverse();
    CHECK_THAT(1. / compliance(0, 0), WithinRel(expected, 1e-9));
}

TEST_CASE("Tension across the layers pulls them apart and tension along them cracks the layer", "[Material]")
{
    const Material m      = layered_test_material();
    const Vector3d normal = Vector3d::UnitZ();
    Voigt          across = Voigt::Zero(), along = Voigt::Zero();
    across(2) = 10.;
    along(0)  = 10.;
    CHECK(utilisation(m, normal, across).mode() == FailureMode::BetweenLayers);
    CHECK_THAT(utilisation(m, normal, across).value(), WithinRel(10. / 20., 1e-12));
    CHECK(utilisation(m, normal, along).mode() == FailureMode::InLayer);
    CHECK_THAT(utilisation(m, normal, along).value(), WithinRel(10. / 40., 1e-12));
    // The same pull on a part printed on its side.
    CHECK(utilisation(m, Vector3d::UnitX(), along).mode() == FailureMode::BetweenLayers);
    // Squeezing layers together does not open them.
    CHECK_THAT(utilisation(m, normal, -across).between_layers, WithinAbs(0., 1e-12));
}

TEST_CASE("Sliding between layers counts only when the material gives a shear strength", "[Material]")
{
    Material m      = layered_test_material();
    Voigt    stress = Voigt::Zero();
    stress(2)       = 10.;
    stress(4)       = 9.;
    CHECK_THAT(utilisation(m, Vector3d::UnitZ(), stress).between_layers, WithinRel(0.5, 1e-12));
    m.shear_strength_across = 15.;
    CHECK_THAT(utilisation(m, Vector3d::UnitZ(), stress).between_layers, WithinRel(std::hypot(0.5, 0.6), 1e-12));
}

TEST_CASE("Impossible materials are refused", "[Material]")
{
    CHECK_NOTHROW(layered_test_material().validate());
    CHECK_THROWS_AS(Material().validate(), std::invalid_argument);
    CHECK_THROWS_AS(Material::isotropic(2000., 0.6, 30.).validate(), std::invalid_argument);
    CHECK_THROWS_AS(Material::isotropic(2000., 0.3, 0.).validate(), std::invalid_argument);
}
