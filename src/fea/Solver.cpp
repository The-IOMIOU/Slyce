// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Solver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <Eigen/Eigenvalues>
#include <Eigen/Geometry>
#include <Eigen/SparseCholesky>

#include <mfem.hpp>

namespace Fea {

using Eigen::Vector3d;

namespace {

// Quadratic tetrahedra: linear ones are far too stiff in bending.
constexpr int ELEMENT_ORDER = 2;

// Strain of each shape function: strain = B * u, with u ordered as MFEM does (all x, then all y, then all z).
using StrainMatrix = Eigen::Matrix<double, 6, Eigen::Dynamic>;

double strain_matrix(const mfem::FiniteElement &el, mfem::ElementTransformation &tr, const mfem::IntegrationPoint &ip, StrainMatrix &b)
{
    const int         n = el.GetDof();
    mfem::DenseMatrix local(n, 3), grad(n, 3);
    tr.SetIntPoint(&ip);
    el.CalcDShape(ip, local);
    mfem::Mult(local, tr.InverseJacobian(), grad);
    b.setZero(6, 3 * n);
    for (int i = 0; i < n; ++i) {
        const double dx = grad(i, 0), dy = grad(i, 1), dz = grad(i, 2);
        b(0, i)         = dx;
        b(1, n + i)     = dy;
        b(2, 2 * n + i) = dz;
        b(3, n + i)     = dz;
        b(3, 2 * n + i) = dy;
        b(4, i)         = dz;
        b(4, 2 * n + i) = dx;
        b(5, i)         = dy;
        b(5, n + i)     = dx;
    }
    return ip.weight * tr.Weight();
}

const mfem::IntegrationRule &integration_rule(const mfem::FiniteElement &el, mfem::ElementTransformation &tr)
{
    return mfem::IntRules.Get(el.GetGeomType(), 2 * tr.OrderGrad(&el));
}

// MFEM's own ElasticityIntegrator only knows materials that are the same in all directions.
class StiffnessIntegrator : public mfem::BilinearFormIntegrator
{
public:
    explicit StiffnessIntegrator(const Matrix6 &stiffness) : m_stiffness(stiffness) {}

    void AssembleElementMatrix(const mfem::FiniteElement &el, mfem::ElementTransformation &tr, mfem::DenseMatrix &out) override
    {
        const int       n = 3 * el.GetDof();
        Eigen::MatrixXd sum = Eigen::MatrixXd::Zero(n, n);
        StrainMatrix    b;
        const auto     &rule = integration_rule(el, tr);
        for (int q = 0; q < rule.GetNPoints(); ++q) {
            const double w = strain_matrix(el, tr, rule.IntPoint(q), b);
            sum.noalias() += w * b.transpose() * (m_stiffness * b);
        }
        out.SetSize(n);
        // Both are column-major.
        Eigen::Map<Eigen::MatrixXd>(out.GetData(), n, n) = sum;
    }

private:
    Matrix6 m_stiffness;
};

// Load of a strain the material wants to take on its own (heating): the stress that would hold it back.
class FreeStrainIntegrator : public mfem::LinearFormIntegrator
{
public:
    explicit FreeStrainIntegrator(const Voigt &held_stress) : m_held_stress(held_stress) {}

    void AssembleRHSElementVect(const mfem::FiniteElement &el, mfem::ElementTransformation &tr, mfem::Vector &out) override
    {
        const int       n   = 3 * el.GetDof();
        Eigen::VectorXd sum = Eigen::VectorXd::Zero(n);
        StrainMatrix    b;
        const auto     &rule = integration_rule(el, tr);
        for (int q = 0; q < rule.GetNPoints(); ++q) {
            const double w = strain_matrix(el, tr, rule.IntPoint(q), b);
            sum.noalias() += w * b.transpose() * m_held_stress;
        }
        out.SetSize(n);
        Eigen::Map<Eigen::VectorXd>(out.GetData(), n) = sum;
    }
    using mfem::LinearFormIntegrator::AssembleRHSElementVect;

private:
    Voigt m_held_stress;
};

// Two-level preconditioner. The smoother (Gauss-Seidel) fixes errors between neighbouring nodes and leaves those that
// stretch over the whole part, which is why it alone needs more steps the finer the mesh. Those are fixed by solving
// the same problem exactly on linear tetrahedra, which have about an eighth of the unknowns.
class TwoLevel : public mfem::Solver
{
public:
    // `fine` is the quadratic problem's matrix. `held` are its supported unknowns.
    TwoLevel(const mfem::SparseMatrix &fine, mfem::Mesh &mesh, const mfem::Array<int> &held, const Matrix6 &stiffness)
        : mfem::Solver(fine.Height()), m_fine(fine), m_vertices(mesh.GetNV()), m_edges(mesh.GetNEdges()), m_is_held(fine.Height(), false)
    {
        // Quadratic unknowns: the vertices, then the middles of the edges.
        MFEM_VERIFY(fine.Height() == 3 * (m_vertices + int(m_edges.size())), "unexpected layout of the unknowns");
        mfem::Array<int> ends, held_coarse;
        for (int e = 0; e < int(m_edges.size()); ++e) {
            mesh.GetEdgeVertices(e, ends);
            m_edges[e] = { ends[0], ends[1] };
        }
        for (int i : held) {
            m_is_held[i] = true;
            if (i < 3 * m_vertices)
                held_coarse.Append(i);
        }

        mfem::H1_FECollection    elements(1, 3);
        mfem::FiniteElementSpace space(&mesh, &elements, 3, mfem::Ordering::byVDIM);
        mfem::BilinearForm       form(&space);
        form.AddDomainIntegrator(new StiffnessIntegrator(stiffness));
        form.Assemble();
        mfem::SparseMatrix coarse;
        form.FormSystemMatrix(held_coarse, coarse);
        using Csr = Eigen::SparseMatrix<double, Eigen::RowMajor, int>;
        m_coarse.compute(Eigen::SparseMatrix<double>(
            Eigen::Map<const Csr>(coarse.Height(), coarse.Width(), coarse.NumNonZeroElems(), coarse.GetI(), coarse.GetJ(), coarse.GetData())));
        if (m_coarse.info() != Eigen::Success)
            throw std::runtime_error("The simulation failed: the mesh is too distorted");
    }

    void SetOperator(const mfem::Operator &) override {}

    // Smooth, correct, smooth backwards: the same both ways round, as conjugate gradients need.
    void Mult(const mfem::Vector &rhs, mfem::Vector &x) const override
    {
        x = 0.;
        m_fine.Gauss_Seidel_forw(rhs, x);

        mfem::Vector rest(rhs.Size());
        m_fine.Mult(x, rest);
        subtract(rhs, rest, rest);
        for (int i = 0; i < rest.Size(); ++i)
            if (m_is_held[i])
                rest(i) = 0.;

        Eigen::VectorXd coarse = Eigen::Map<const Eigen::VectorXd>(rest.GetData(), 3 * m_vertices);
        for (size_t e = 0; e < m_edges.size(); ++e)
            for (int c = 0; c < 3; ++c)
                for (int end : m_edges[e])
                    coarse(3 * end + c) += 0.5 * rest(3 * (m_vertices + int(e)) + c);
        for (int i = 0; i < coarse.size(); ++i)
            if (m_is_held[i])
                coarse(i) = 0.;
        coarse = m_coarse.solve(coarse).eval();

        for (int i = 0; i < coarse.size(); ++i)
            x(i) += coarse(i);
        for (size_t e = 0; e < m_edges.size(); ++e)
            for (int c = 0; c < 3; ++c) {
                const int i = 3 * (m_vertices + int(e)) + c;
                if (!m_is_held[i])
                    x(i) += 0.5 * (coarse(3 * m_edges[e][0] + c) + coarse(3 * m_edges[e][1] + c));
            }

        m_fine.Gauss_Seidel_back(rhs, x);
    }

private:
    const mfem::SparseMatrix                          &m_fine;
    int                                                m_vertices;
    std::vector<std::array<int, 2>>                    m_edges;
    std::vector<bool>                                  m_is_held;
    Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>> m_coarse;
};

// MFEM has no other way out of a running solve than an exception.
class CancelCheck : public mfem::IterativeSolverController
{
public:
    explicit CancelCheck(const KeepGoing &keep_going) : m_keep_going(keep_going) {}

    void MonitorResidual(int it, mfem::real_t, const mfem::Vector &, bool) override
    {
        if (m_keep_going && !m_keep_going())
            throw Canceled();
    }

private:
    const KeepGoing &m_keep_going;
};

mfem::Mesh to_mfem(const TetMesh &in)
{
    if (in.tets.empty())
        throw std::invalid_argument("The part has no volume to simulate");
    mfem::Mesh mesh(3, int(in.vertices.size()), int(in.tets.size()), 0, 3);
    for (const Vector3d &v : in.vertices)
        mesh.AddVertex(v.x(), v.y(), v.z());
    for (std::array<int, 4> t : in.tets) {
        const Vector3d &o = in.vertices[t[0]];
        if ((in.vertices[t[1]] - o).cross(in.vertices[t[2]] - o).dot(in.vertices[t[3]] - o) < 0.)
            std::swap(t[2], t[3]);
        mesh.AddTet(t.data());
    }
    mesh.FinalizeTetMesh(1, 0, false);
    return mesh;
}

struct SurfaceTriangle
{
    Vector3d centre, normal;
    double   area;
};

std::vector<SurfaceTriangle> surface_of(mfem::Mesh &mesh)
{
    std::vector<SurfaceTriangle> out;
    out.reserve(mesh.GetNBE());
    for (int i = 0; i < mesh.GetNBE(); ++i) {
        // MFEM turns boundary triangles so that their corners run anticlockwise seen from outside.
        const int      *v = mesh.GetBdrElement(i)->GetVertices();
        const Vector3d  a(mesh.GetVertex(v[0])), b(mesh.GetVertex(v[1])), c(mesh.GetVertex(v[2]));
        const Vector3d  n = (b - a).cross(c - a);
        out.push_back({ (a + b + c) / 3., n.normalized(), 0.5 * n.norm() });
    }
    return out;
}

// Which surface triangles each support and load acts on, as MFEM attribute markers. A triangle has one attribute but
// may be both held and loaded, so each combination of conditions gets its own attribute.
class SurfaceMarkers
{
public:
    SurfaceMarkers(mfem::Mesh &mesh, const std::vector<const Selector *> &conditions) : m_areas(conditions.size(), 0.)
    {
        const std::vector<SurfaceTriangle>    surface = surface_of(mesh);
        std::map<std::vector<bool>, int> attributes;
        for (size_t i = 0; i < surface.size(); ++i) {
            std::vector<bool> hit(conditions.size());
            for (size_t c = 0; c < conditions.size(); ++c)
                if ((*conditions[c])(surface[i].centre, surface[i].normal)) {
                    hit[c] = true;
                    m_areas[c] += surface[i].area;
                }
            mesh.SetBdrAttribute(int(i), attributes.try_emplace(hit, int(attributes.size()) + 1).first->second);
        }
        mesh.SetAttributes();

        m_markers.resize(conditions.size());
        for (size_t c = 0; c < conditions.size(); ++c) {
            m_markers[c].SetSize(int(attributes.size()));
            for (const auto &[hit, attribute] : attributes)
                m_markers[c][attribute - 1] = hit[c] ? 1 : 0;
            if (m_areas[c] <= 0.)
                throw std::invalid_argument("A support or load does not touch the part's surface");
        }
    }

    mfem::Array<int> &marker(size_t condition) { return m_markers[condition]; }
    double            area(size_t condition) const { return m_areas[condition]; }

private:
    std::vector<mfem::Array<int>> m_markers;
    std::vector<double>           m_areas;
};

// The part must not be able to shift or turn as a whole, or there is no single answer. Checks that the held
// unknowns see all six rigid motions.
bool is_held(const mfem::FiniteElementSpace &space, const mfem::GridFunction &positions, const mfem::Array<int> &held)
{
    std::vector<bool> is_fixed(space.GetVSize(), false);
    for (int i : held)
        is_fixed[i] = true;

    Vector3d lo = Vector3d::Constant(std::numeric_limits<double>::max()), hi = -lo;
    std::vector<std::pair<Vector3d, int>> points;
    for (int node = 0; node < space.GetNDofs(); ++node) {
        const Vector3d p(positions(space.DofToVDof(node, 0)), positions(space.DofToVDof(node, 1)), positions(space.DofToVDof(node, 2)));
        lo = lo.cwiseMin(p);
        hi = hi.cwiseMax(p);
        for (int c = 0; c < 3; ++c)
            if (is_fixed[space.DofToVDof(node, c)])
                points.emplace_back(p, c);
    }
    if (points.empty())
        return false;

    const Vector3d centre = 0.5 * (lo + hi);
    const double   size   = (hi - lo).norm();
    Matrix6        seen   = Matrix6::Zero();
    for (const auto &[p, c] : points) {
        Voigt motion;
        motion.head<3>() = Vector3d::Unit(c);
        // The c-th component of (axis x r), for each axis.
        motion.tail<3>() = ((p - centre) / size).cross(Vector3d::Unit(c));
        seen += motion * motion.transpose();
    }
    const auto values = Eigen::SelfAdjointEigenSolver<Matrix6>(seen, Eigen::EigenvaluesOnly).eigenvalues();
    return values(0) > 1e-9 * values(5);
}

Result solve_unchecked(const Problem &problem, const KeepGoing &keep_going)
{
    problem.material.validate();
    const Matrix6 stiff       = stiffness(problem.material, problem.layer_normal);
    const Voigt   free_strain = problem.heating * thermal_expansion(problem.material, problem.layer_normal);

    mfem::Mesh                    mesh = to_mfem(problem.mesh);
    std::vector<const Selector *> conditions;
    for (const Support &s : problem.supports)
        conditions.push_back(&s.where);
    for (const Force &f : problem.forces)
        conditions.push_back(&f.where);
    for (const Pressure &p : problem.pressures)
        conditions.push_back(&p.where);
    SurfaceMarkers surface(mesh, conditions);

    mfem::H1_FECollection    elements(ELEMENT_ORDER, 3);
    mfem::FiniteElementSpace space(&mesh, &elements, 3, mfem::Ordering::byVDIM);

    mfem::Array<int> held;
    for (size_t i = 0; i < problem.supports.size(); ++i) {
        const bool directions[3] = { problem.supports[i].x, problem.supports[i].y, problem.supports[i].z };
        for (int c = 0; c < 3; ++c)
            if (directions[c]) {
                mfem::Array<int> dofs;
                space.GetEssentialTrueDofs(surface.marker(i), dofs, c);
                held.Append(dofs);
            }
    }
    held.Sort();
    held.Unique();
    {
        mfem::GridFunction              positions(&space);
        mfem::VectorFunctionCoefficient where(3, [](const mfem::Vector &x, mfem::Vector &out) { out = x; });
        positions.ProjectCoefficient(where);
        if (!is_held(space, positions, held))
            throw std::invalid_argument("The part can still move freely; hold it at more places");
    }

    // The coefficients are used when the form is assembled, so they have to outlive it. A deque never moves them.
    std::deque<mfem::VectorConstantCoefficient> vectors;
    std::deque<mfem::ConstantCoefficient>       scalars;
    const auto                                  coefficient = [&vectors](const Vector3d &v) -> mfem::VectorConstantCoefficient & {
        mfem::Vector values(3);
        for (int c = 0; c < 3; ++c)
            values(c) = v(c);
        return vectors.emplace_back(values);
    };
    mfem::LinearForm load(&space);
    size_t           condition = problem.supports.size();
    for (const Force &f : problem.forces) {
        load.AddBoundaryIntegrator(new mfem::VectorBoundaryLFIntegrator(coefficient(f.total / surface.area(condition))), surface.marker(condition));
        ++condition;
    }
    for (const Pressure &p : problem.pressures) {
        // Against the outward normal.
        load.AddBoundaryIntegrator(new mfem::VectorBoundaryFluxLFIntegrator(scalars.emplace_back(-p.pressure)), surface.marker(condition));
        ++condition;
    }
    if (!problem.body_force.isZero())
        load.AddDomainIntegrator(new mfem::VectorDomainLFIntegrator(coefficient(problem.body_force)));
    if (!free_strain.isZero())
        load.AddDomainIntegrator(new FreeStrainIntegrator(stiff * free_strain));
    load.Assemble();

    mfem::BilinearForm form(&space);
    form.AddDomainIntegrator(new StiffnessIntegrator(stiff));
    form.Assemble();
    if (keep_going && !keep_going())
        throw Canceled();

    mfem::GridFunction moved(&space);
    moved = 0.;
    mfem::SparseMatrix matrix;
    mfem::Vector       x, rhs;
    form.FormLinearSystem(held, moved, load, matrix, x, rhs);

    Result out;
    out.unknowns = matrix.Height();
    if (rhs.Normlinf() > 0.) {
        TwoLevel         preconditioner(matrix, mesh, held, stiff);
        CancelCheck      cancel(keep_going);
        mfem::CGSolver   cg;
        cg.SetRelTol(1e-8);
        cg.SetMaxIter(2000);
        cg.SetPrintLevel(-1);
        cg.SetPreconditioner(preconditioner);
        cg.SetOperator(matrix);
        cg.SetController(cancel);
        cg.Mult(rhs, x);
        out.iterations = cg.GetNumIterations();
        if (!cg.GetConverged())
            throw std::runtime_error("The simulation did not settle on an answer; the mesh may be too distorted");
    }
    form.RecoverFEMSolution(x, load, moved);

    // Stress is computed in each tetrahedron at its corners and averaged where they meet, weighted by volume.
    const size_t        vertices = problem.mesh.vertices.size();
    std::vector<double> weight(vertices, 0.);
    out.stress.assign(vertices, Voigt::Zero());
    const mfem::IntegrationRule &corners = *mfem::Geometries.GetVertices(mfem::Geometry::TETRAHEDRON);
    for (int e = 0; e < mesh.GetNE(); ++e) {
        const mfem::FiniteElement   &el = *space.GetFE(e);
        mfem::ElementTransformation &tr = *space.GetElementTransformation(e);
        mfem::Array<int>             dofs;
        mfem::Vector                 values;
        space.GetElementVDofs(e, dofs);
        moved.GetSubVector(dofs, values);
        const Eigen::Map<const Eigen::VectorXd> u(values.GetData(), values.Size());
        const double                            volume = mesh.GetElementVolume(e);
        const int                              *v      = mesh.GetElement(e)->GetVertices();
        StrainMatrix                            b;
        for (int i = 0; i < 4; ++i) {
            strain_matrix(el, tr, corners.IntPoint(i), b);
            const Voigt strain = b * u;
            out.stress[v[i]] += volume * (stiff * (strain - free_strain));
            weight[v[i]] += volume;
        }
    }

    out.displacement.resize(vertices);
    out.used.resize(vertices);
    double highest = 0.;
    for (size_t i = 0; i < vertices; ++i) {
        // The first unknowns of an H1 space sit on the vertices, in order.
        for (int c = 0; c < 3; ++c)
            out.displacement[i](c) = moved(space.DofToVDof(int(i), c));
        out.max_displacement = std::max(out.max_displacement, out.displacement[i].norm());
        if (weight[i] > 0.)
            out.stress[i] /= weight[i];
        out.used[i] = utilisation(problem.material, problem.layer_normal, out.stress[i]);
        if (out.used[i].value() > highest) {
            highest     = out.used[i].value();
            out.weakest = int(i);
            out.mode    = out.used[i].mode();
        }
    }
    out.safety_factor = highest > 0. ? 1. / highest : std::numeric_limits<double>::infinity();
    out.shear_checked = problem.material.shear_strength_across.has_value();
    if (out.weakest >= 0)
        for (int c = 0; c < 3; ++c)
            out.weakest_at_support |= held.FindSorted(space.DofToVDof(out.weakest, c)) >= 0;
    return out;
}

} // namespace

Result solve(const Problem &problem, const KeepGoing &keep_going)
{
    try {
        return solve_unchecked(problem, keep_going);
    } catch (const mfem::ErrorException &e) {
        throw std::runtime_error(std::string("The simulation failed: ") + e.what());
    }
}

} // namespace Fea
