// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "libslic3r/NonplanarCollision.hpp"

#include "libslic3r/GCode/GCodeProcessor.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

namespace Slic3r {
namespace Nonplanar {

namespace {

constexpr float kNoPlastic = -std::numeric_limits<float>::infinity();
constexpr int   kBlock     = 16; // cells per coarse block side

// Height of the plastic top per cell, with a coarse per-block maximum so most queries skip whole blocks.
class HeightMap
{
public:
    HeightMap(const SweepParams &p) : m_p(p)
    {
        m_nx  = std::max(1, int(std::ceil((p.max.x() - p.min.x()) / p.cell)));
        m_ny  = std::max(1, int(std::ceil((p.max.y() - p.min.y()) / p.cell)));
        m_bnx = (m_nx + kBlock - 1) / kBlock;
        m_bny = (m_ny + kBlock - 1) / kBlock;
        m_h.assign(size_t(m_nx) * size_t(m_ny), kNoPlastic);
        m_bmax.assign(size_t(m_bnx) * size_t(m_bny), kNoPlastic);
    }

    double top() const { return m_top; }

    // Raise the cells within width/2 of segment a-b to the segment's height at the nearest point.
    void deposit(const Vec3d &a, const Vec3d &b, double width)
    {
        const double r  = 0.5 * width;
        int          i0, j0, i1, j1;
        if (! cell_range(Vec2d(std::min(a.x(), b.x()) - r, std::min(a.y(), b.y()) - r),
                         Vec2d(std::max(a.x(), b.x()) + r, std::max(a.y(), b.y()) + r), i0, j0, i1, j1))
            return;
        const Vec2d  a2 = a.head<2>(), d = b.head<2>() - a2;
        const double len2 = d.squaredNorm();
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i) {
                const Vec2d  c = centre(i, j);
                const double t = len2 > 0. ? std::clamp((c - a2).dot(d) / len2, 0., 1.) : 0.;
                if ((a2 + t * d - c).squaredNorm() > r * r)
                    continue;
                raise(i, j, float(a.z() + t * (b.z() - a.z())));
            }
    }

    // Finds a cell within the box [lo, hi] whose plastic stands above `limit` and whose centre satisfies
    // `inside`; reports the first one found.
    template<class Inside>
    bool find_above(const Vec2d &lo, const Vec2d &hi, double limit, Inside &&inside, Vec2d &where, double &height) const
    {
        if (m_top <= limit)
            return false;
        int i0, j0, i1, j1;
        if (! cell_range(lo, hi, i0, j0, i1, j1))
            return false;
        for (int bj = j0 / kBlock; bj <= j1 / kBlock; ++bj)
            for (int bi = i0 / kBlock; bi <= i1 / kBlock; ++bi) {
                if (m_bmax[size_t(bj) * m_bnx + bi] <= limit)
                    continue;
                const int ci0 = std::max(i0, bi * kBlock), ci1 = std::min(i1, bi * kBlock + kBlock - 1);
                const int cj0 = std::max(j0, bj * kBlock), cj1 = std::min(j1, bj * kBlock + kBlock - 1);
                for (int j = cj0; j <= cj1; ++j)
                    for (int i = ci0; i <= ci1; ++i) {
                        const float h = m_h[size_t(j) * m_nx + i];
                        if (h <= limit)
                            continue;
                        const Vec2d c = centre(i, j);
                        if (! inside(c))
                            continue;
                        where  = c;
                        height = h;
                        return true;
                    }
            }
        return false;
    }

private:
    Vec2d centre(int i, int j) const { return m_p.min + Vec2d((i + 0.5) * m_p.cell, (j + 0.5) * m_p.cell); }

    bool cell_range(const Vec2d &lo, const Vec2d &hi, int &i0, int &j0, int &i1, int &j1) const
    {
        i0 = std::max(0, int(std::floor((lo.x() - m_p.min.x()) / m_p.cell)));
        j0 = std::max(0, int(std::floor((lo.y() - m_p.min.y()) / m_p.cell)));
        i1 = std::min(m_nx - 1, int(std::floor((hi.x() - m_p.min.x()) / m_p.cell)));
        j1 = std::min(m_ny - 1, int(std::floor((hi.y() - m_p.min.y()) / m_p.cell)));
        return i0 <= i1 && j0 <= j1;
    }

    void raise(int i, int j, float h)
    {
        float &cell = m_h[size_t(j) * m_nx + i];
        if (h <= cell)
            return;
        cell        = h;
        float &bmax = m_bmax[size_t(j / kBlock) * m_bnx + i / kBlock];
        bmax        = std::max(bmax, h);
        m_top       = std::max(m_top, double(h));
    }

    const SweepParams &m_p;
    int                m_nx { 0 }, m_ny { 0 }, m_bnx { 0 }, m_bny { 0 };
    std::vector<float> m_h, m_bmax;
    double             m_top { -std::numeric_limits<double>::infinity() };
};

// Point in a convex outline, either winding. Outlines with fewer than 3 points contain nothing.
bool inside_convex(const std::vector<Vec2d> &poly, const Vec2d &p)
{
    if (poly.size() < 3)
        return false;
    int sign = 0;
    for (size_t k = 0; k < poly.size(); ++k) {
        const Vec2d &a = poly[k], &b = poly[(k + 1) % poly.size()];
        const double cr = (b - a).x() * (p - a).y() - (b - a).y() * (p - a).x();
        const int    s  = cr > 0. ? 1 : (cr < 0. ? -1 : 0);
        if (s == 0)
            continue;
        if (sign == 0)
            sign = s;
        else if (s != sign)
            return false;
    }
    return true;
}

std::vector<Vec2d> circle(double r, int n = 48)
{
    // Circumscribed polygon, so the outline never falls short of the circle.
    const double R = r / std::cos(3.14159265358979323846 / n);
    std::vector<Vec2d> out;
    out.reserve(n);
    for (int k = 0; k < n; ++k) {
        const double t = 2. * 3.14159265358979323846 * k / n;
        out.emplace_back(R * std::cos(t), R * std::sin(t));
    }
    return out;
}

} // namespace

HeadProfile sweep_head_bambu_x1_p1(double nozzle_height, double clearance_radius)
{
    HeadProfile head = HeadProfile::bambu_x1_p1_stock_sock();
    HeadTier    body;
    body.height  = nozzle_height;
    body.outline = circle(clearance_radius);
    head.tiers.push_back(std::move(body));
    return head;
}

SweepResult sweep(const std::vector<SweepMove> &moves, const Vec3d &start, const HeadProfile &head, const SweepParams &params)
{
    SweepResult result;
    HeightMap   map(params);

    // Bounding boxes of the tier outlines, relative to the nozzle axis.
    std::vector<std::pair<Vec2d, Vec2d>> boxes;
    for (const HeadTier &tier : head.tiers) {
        Vec2d lo(0., 0.), hi(0., 0.);
        for (const Vec2d &p : tier.outline) {
            lo = lo.cwiseMin(p);
            hi = hi.cwiseMax(p);
        }
        boxes.emplace_back(lo, hi);
    }
    const double rtip = params.nozzle_tip_radius;
    const double step = 0.5 * params.cell;

    auto check_at = [&](size_t move_idx, const Vec3d &tip) {
        Vec2d       where;
        double      height = 0.;
        const Vec2d xy     = tip.head<2>();
        // The nozzle itself.
        if (map.find_above(xy - Vec2d(rtip, rtip), xy + Vec2d(rtip, rtip), tip.z() + params.nozzle_tolerance,
                           [&](const Vec2d &c) { return (c - xy).squaredNorm() <= rtip * rtip; }, where, height)) {
            result.collisions.push_back({ move_idx, tip, -1, where, height, height - tip.z() - params.nozzle_tolerance });
            return;
        }
        for (size_t t = 0; t < head.tiers.size(); ++t) {
            const double limit = tip.z() + head.tiers[t].height - head.margin;
            if (map.find_above(xy + boxes[t].first, xy + boxes[t].second, limit,
                               [&](const Vec2d &c) { return inside_convex(head.tiers[t].outline, c - xy); }, where, height)) {
                result.collisions.push_back({ move_idx, tip, int(t), where, height, height - limit });
                return;
            }
        }
    };

    Vec3d pos = start;
    for (size_t m = 0; m < moves.size() && result.collisions.size() < params.max_reports; ++m) {
        const SweepMove &mv  = moves[m];
        const Vec3d      d   = mv.to - pos;
        const int        n   = std::max(1, int(std::ceil(d.head<2>().norm() / step)));
        // Skip whole moves that stay above everything printed so far by more than the lowest allowance.
        const double low_z = std::min(pos.z(), mv.to.z());
        double allowance = params.nozzle_tolerance;
        for (const HeadTier &tier : head.tiers)
            allowance = std::min(allowance, tier.height - head.margin);
        if (map.top() > low_z + allowance) {
            const size_t before = result.collisions.size();
            for (int k = 0; k <= n && result.collisions.size() == before; ++k)
                check_at(m, pos + d * (double(k) / n));
        }
        if (mv.extrude && mv.width > 0.f)
            map.deposit(pos, mv.to, mv.width);
        pos = mv.to;
        ++result.moves_checked;
    }
    return result;
}

std::vector<SweepMove> moves_from_gcode(const GCodeProcessorResult &result)
{
    std::vector<SweepMove> out;
    out.reserve(result.moves.size());
    for (const GCodeProcessorResult::MoveVertex &v : result.moves) {
        SweepMove mv;
        mv.to      = v.position.cast<double>();
        mv.extrude = v.type == EMoveType::Extrude && v.width > 0.f;
        mv.width   = mv.extrude ? v.width : 0.f;
        out.push_back(mv);
    }
    return out;
}

} // namespace Nonplanar
} // namespace Slic3r
