// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Gears.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <utility>

#include "ClipperUtils.hpp"
#include "Tesselate.hpp"
#include "TriangleMesh.hpp"
#include "libslic3r.h"

namespace Slic3r::Gears {

namespace {

constexpr double kPi = 3.14159265358979323846;

double rad(double deg) { return deg * kPi / 180.0; }

Point pt(double x, double y) { return Point(scaled<coord_t>(x), scaled<coord_t>(y)); }

Polygon circle(double r, int segments)
{
    Polygon p;
    p.points.reserve(segments);
    for (int i = 0; i < segments; ++i) {
        const double a = 2.0 * kPi * i / segments;
        p.points.emplace_back(pt(r * std::cos(a), r * std::sin(a)));
    }
    return p;
}

int circle_segments(double r, double max_segment = 0.2)
{
    return std::clamp(int(std::ceil(2.0 * kPi * r / max_segment)), 48, 4096);
}

// The rack cutter of one gap, in rack coordinates: u along the reference line, v the depth towards the gear's
// centre measured from the cutter's reference line. ISO 53 shape: straight flanks at the pressure angle, tip at
// the dedendum depth, corners rounded with the tip fillet.
struct Cutter
{
    double w0, tan_a, cos_a, sin_a, v_tip, rho, uc, vc, v_tangent;

    explicit Cutter(const GearSpec &s)
    {
        const double m     = s.module;
        const double alpha = rad(s.pressure_angle_deg);
        tan_a = std::tan(alpha);
        cos_a = std::cos(alpha);
        sin_a = std::sin(alpha);
        // Backlash thins the gear's tooth, so it widens the cutter.
        w0    = kPi * m / 4.0 + s.backlash / 2.0;
        v_tip = s.dedendum * m;
        // The largest fillet that still fits the cutter tip.
        const double rho_max = std::max(0.0, (w0 - v_tip * tan_a) / (1.0 / cos_a - tan_a));
        rho       = std::min(s.tip_fillet * m, rho_max);
        vc        = v_tip - rho;
        uc        = w0 - vc * tan_a - rho / cos_a;
        v_tangent = vc + rho * sin_a; // where the fillet meets the flank
    }

    bool inside(double u, double v) const
    {
        if (v > v_tip)
            return false;
        u = std::abs(u);
        if (v <= v_tangent)
            return u <= w0 - v * tan_a;
        if (u <= uc)
            return true;
        return (u - uc) * (u - uc) + (v - vc) * (v - vc) <= rho * rho;
    }

    // Outline of the cutter tooth from v_top (outside the blank) to the tip, in (u, v).
    std::vector<Vec2d> outline(double v_top) const
    {
        std::vector<Vec2d> right;
        right.emplace_back(w0 - v_top * tan_a, v_top);
        right.emplace_back(uc + rho * cos_a, v_tangent);
        const int arc = 8;
        for (int i = 1; i <= arc; ++i) {
            const double a = std::atan2(sin_a, cos_a) + (kPi / 2.0 - std::atan2(sin_a, cos_a)) * i / arc;
            right.emplace_back(uc + rho * std::cos(a), vc + rho * std::sin(a));
        }
        std::vector<Vec2d> out(right.begin(), right.end());
        for (auto it = right.rbegin(); it != right.rend(); ++it)
            if (std::abs(it->x()) > 1e-9)
                out.emplace_back(-it->x(), it->y());
        return out;
    }
};

// Maps a rack point at roll angle phi into the gear's frame. The gear turns by phi while the rack, tangent to
// the pitch circle at the top (y = r_pitch), moves by -r_pitch * phi; the reference line sits x * m further out.
Vec2d rack_to_gear(const Vec2d &uv, double phi, double r_pitch, double shift_mm)
{
    const double fx = uv.x() - r_pitch * phi;
    const double fy = r_pitch + shift_mm - uv.y();
    const double c = std::cos(phi), s = std::sin(phi);
    return {c * fx + s * fy, -s * fx + c * fy};
}

double roll_limit(const GearSpec &s, double r_pitch, double r_tip)
{
    return std::min(kPi, (r_tip + 3.0 * s.module) / r_pitch);
}

} // namespace

double involute(double alpha) { return std::tan(alpha) - alpha; }

double inverse_involute(double v)
{
    if (v <= 0)
        return 0;
    double a = std::cbrt(3.0 * v);
    for (int i = 0; i < 60; ++i) {
        const double t  = std::tan(a);
        const double da = (involute(a) - v) / (t * t);
        a -= da;
        if (std::abs(da) < 1e-14)
            break;
    }
    return a;
}

double min_profile_shift(int teeth, double pressure_angle_deg)
{
    const double s = std::sin(rad(pressure_angle_deg));
    return 1.0 - teeth * s * s / 2.0;
}

double tooth_thickness_at(const GearSpec &spec, double r)
{
    const double alpha  = rad(spec.pressure_angle_deg);
    const double rp     = spec.module * spec.teeth / 2.0;
    const double rb     = rp * std::cos(alpha);
    const double s_p    = spec.module * (kPi / 2.0 + 2.0 * spec.profile_shift * std::tan(alpha)) - spec.backlash;
    const double alphar = r > rb ? std::acos(rb / r) : 0.0;
    return 2.0 * r * (s_p / (2.0 * rp) + involute(alpha) - involute(alphar));
}

GearRadii gear_radii(const GearSpec &spec)
{
    const double m = spec.module;
    GearRadii    g;
    g.pitch = m * spec.teeth / 2.0;
    g.base  = g.pitch * std::cos(rad(spec.pressure_angle_deg));
    g.tip   = g.pitch + m * (spec.addendum + spec.profile_shift) - spec.tip_reduction;
    g.root  = g.pitch - m * (spec.dedendum - spec.profile_shift);
    const double min_land = 0.2 * m;
    if (tooth_thickness_at(spec, g.tip) < min_land) {
        double lo = std::max(g.base, g.root), hi = g.tip;
        for (int i = 0; i < 60; ++i) {
            const double mid = 0.5 * (lo + hi);
            (tooth_thickness_at(spec, mid) < min_land ? hi : lo) = mid;
        }
        g.tip = lo;
    }
    return g;
}

Polygon bore_polygon(const Bore &bore)
{
    const double r = 0.5 * (bore.shaft_diameter + bore.fit_clearance);
    Polygon      hole;
    switch (bore.type) {
    case BoreType::None: return hole;
    case BoreType::Round: hole = circle(r, circle_segments(r, 0.1)); break;
    case BoreType::DFlat: {
        hole              = circle(r, circle_segments(r, 0.1));
        const coord_t lim = scaled<coord_t>(r - bore.flat_depth);
        for (Point &p : hole.points)
            p.x() = std::min(p.x(), lim);
        break;
    }
    case BoreType::CrossAxle: {
        const double a = 0.5 * (bore.cross_arm + bore.fit_clearance);
        hole.points    = {pt(r, -a), pt(r, a), pt(a, a), pt(a, r), pt(-a, r), pt(-a, a),
                          pt(-r, a), pt(-r, -a), pt(-a, -a), pt(-a, -r), pt(a, -r), pt(a, -a)};
        break;
    }
    }
    if (bore.crush_ribs > 0 && bore.type != BoreType::CrossAxle) {
        // Ribs are half-discs of material centred on the hole's wall.
        Polygons ribs;
        for (int i = 0; i < bore.crush_ribs; ++i) {
            const double a = 2.0 * kPi * (i + 0.5) / bore.crush_ribs;
            Polygon      rib = circle(bore.rib_height, 16);
            rib.translate(pt(r * std::cos(a), r * std::sin(a)));
            ribs.emplace_back(std::move(rib));
        }
        ExPolygons cut = diff_ex(Polygons{hole}, ribs);
        if (!cut.empty())
            hole = std::max_element(cut.begin(), cut.end(), [](auto &a, auto &b) { return a.area() < b.area(); })->contour;
    }
    hole.make_counter_clockwise();
    return hole;
}

ExPolygon gear_section(const GearSpec &spec)
{
    const GearRadii g     = gear_radii(spec);
    const Cutter    cut(spec);
    const double    shift = spec.profile_shift * spec.module;
    // The cutter's top lies outside the blank; its tip goes to the root circle.
    const std::vector<Vec2d> rack = cut.outline(-(spec.addendum + 0.5) * spec.module + spec.tip_reduction);

    // Every position of the cutter while it rolls through one gap.
    const double phi_max = roll_limit(spec, g.pitch, g.tip);
    const int    steps   = std::max(64, int(std::ceil(2.0 * phi_max * g.pitch / (0.05 * spec.module))));
    Polygons     positions;
    positions.reserve(steps + 1);
    for (int i = 0; i <= steps; ++i) {
        const double phi = -phi_max + 2.0 * phi_max * i / steps;
        Polygon      p;
        p.points.reserve(rack.size());
        for (const Vec2d &uv : rack) {
            const Vec2d q = rack_to_gear(uv, phi, g.pitch, shift);
            p.points.emplace_back(pt(q.x(), q.y()));
        }
        p.make_counter_clockwise();
        positions.emplace_back(std::move(p));
    }
    Polygons gap = union_(positions);

    // The gap was cut at +90 deg. Put the first tooth on +X, then copy the gap round the gear.
    const double first = -kPi / 2.0 - kPi / spec.teeth;
    Polygons     gaps;
    gaps.reserve(gap.size() * spec.teeth);
    for (int k = 0; k < spec.teeth; ++k)
        for (Polygon p : gap) {
            p.rotate(first + 2.0 * kPi * k / spec.teeth);
            gaps.emplace_back(std::move(p));
        }

    Polygons blank{circle(g.tip, circle_segments(g.tip))};
    if (Polygon hole = bore_polygon(spec.bore); !hole.empty())
        gaps.emplace_back(std::move(hole));
    ExPolygons result = diff_ex(blank, gaps);
    if (result.empty())
        return {};
    ExPolygon section = std::move(*std::max_element(result.begin(), result.end(),
                                                    [](const ExPolygon &a, const ExPolygon &b) { return a.area() < b.area(); }));
    // The union of many cutter positions leaves tiny facets along the flanks.
    section.contour.douglas_peucker(scaled<double>(0.002));
    return section;
}

indexed_triangle_set extrude_section(const ExPolygon &section, double height, const std::function<double(double)> &twist, int slices)
{
    slices = std::max(1, slices);
    std::vector<stl_vertex>                  vertices;
    std::vector<stl_triangle_vertex_indices> indices;

    auto contour_at = [&](double z) {
        Polygon c = section.contour;
        if (twist)
            if (const double a = twist(z); a != 0.0)
                c.rotate(a);
        return c;
    };
    // Side walls of one loop between consecutive levels. Contours are CCW and holes CW, so (b_i, b_i+1, t_i+1)
    // faces away from the material in both cases.
    auto walls = [&](const std::vector<Polygon> &levels, const std::vector<double> &zs) {
        for (size_t s = 0; s + 1 < levels.size(); ++s) {
            const Points &lo = levels[s].points, &hi = levels[s + 1].points;
            const int     base = int(vertices.size());
            const int     n    = int(lo.size());
            for (const Point &p : lo)
                vertices.emplace_back(float(unscaled(p.x())), float(unscaled(p.y())), float(zs[s]));
            for (const Point &p : hi)
                vertices.emplace_back(float(unscaled(p.x())), float(unscaled(p.y())), float(zs[s + 1]));
            for (int i = 0; i < n; ++i) {
                const int j = (i + 1) % n;
                indices.emplace_back(base + i, base + j, base + n + j);
                indices.emplace_back(base + i, base + n + j, base + n + i);
            }
        }
    };
    auto cap = [&](const ExPolygon &ex, double z, bool up) {
        const std::vector<Vec2d> tris = triangulate_expolygon_2d(ex, up ? NORMALS_UP : NORMALS_DOWN);
        const int                base = int(vertices.size());
        for (const Vec2d &v : tris)
            vertices.emplace_back(float(v.x()), float(v.y()), float(z));
        for (int i = 0; i + 2 < int(tris.size()); i += 3)
            indices.emplace_back(base + i, base + i + 1, base + i + 2);
    };

    std::vector<double>  zs(slices + 1);
    std::vector<Polygon> outer(slices + 1);
    for (int s = 0; s <= slices; ++s) {
        zs[s]    = height * s / slices;
        outer[s] = contour_at(zs[s]);
    }
    walls(outer, zs);
    for (const Polygon &hole : section.holes)
        walls(std::vector<Polygon>(slices + 1, hole), zs);

    ExPolygon bottom = section, top = section;
    bottom.contour   = outer.front();
    top.contour      = outer.back();
    cap(bottom, 0.0, false);
    cap(top, height, true);

    // Caps and walls are built from the same scaled points, so equal vertices weld exactly.
    indexed_triangle_set its(std::move(indices), std::move(vertices));
    its_merge_vertices(its);
    return its;
}

indexed_triangle_set gear_mesh(const GearSpec &spec)
{
    const ExPolygon section = gear_section(spec);
    if (section.empty())
        return {};
    const double h = spec.face_width;
    if (spec.style == GearStyle::Spur || spec.helix_angle_deg == 0.0)
        return extrude_section(section, h);
    // A point on the pitch circle advances by z * tan(beta) along the circumference.
    const double rate = std::tan(rad(spec.helix_angle_deg)) / gear_radii(spec).pitch;
    // Steps of at most 0.5 deg of twist or 0.5 mm of height.
    const double total = std::abs(rate) * (spec.style == GearStyle::Herringbone ? h / 2.0 : h);
    int          slices = std::max(int(std::ceil(total / rad(0.5))), int(std::ceil(h / 0.5)));
    if (spec.style == GearStyle::Herringbone) {
        slices += slices % 2; // a level exactly at the middle
        return extrude_section(section, h, [rate, h](double z) { return rate * (z <= h / 2.0 ? z : h - z); }, slices);
    }
    return extrude_section(section, h, [rate](double z) { return rate * z; }, slices);
}

// --- Pairs ------------------------------------------------------------------------------------------------

double working_pressure_angle(int z1, int z2, double x_sum, double pressure_angle_deg)
{
    const double alpha = rad(pressure_angle_deg);
    return inverse_involute(2.0 * std::tan(alpha) * x_sum / double(z1 + z2) + involute(alpha));
}

double center_distance(int z1, int z2, double module, double x_sum, double pressure_angle_deg)
{
    const double alpha = rad(pressure_angle_deg);
    return 0.5 * (z1 + z2) * module * std::cos(alpha) / std::cos(working_pressure_angle(z1, z2, x_sum, pressure_angle_deg));
}

std::optional<double> shift_sum_for_center(int z1, int z2, double module, double center, double pressure_angle_deg)
{
    const double alpha = rad(pressure_angle_deg);
    const double c     = 0.5 * (z1 + z2) * module * std::cos(alpha) / center;
    if (c >= 1.0 || c <= 0.0)
        return std::nullopt;
    const double alpha_w = std::acos(c);
    return (involute(alpha_w) - involute(alpha)) * (z1 + z2) / (2.0 * std::tan(alpha));
}

std::optional<GearPair> make_pair(GearSpec pinion, GearSpec gear, double center)
{
    constexpr double x_lo = -0.5, x_hi = 1.0;
    const double     pa   = pinion.pressure_angle_deg;
    const double     m    = pinion.module;
    const int        z1 = pinion.teeth, z2 = gear.teeth;
    if (z1 < 4 || z2 < 4 || gear.module != m || gear.pressure_angle_deg != pa)
        return std::nullopt;
    const double xmin1 = std::max(x_lo, min_profile_shift(z1, pa));
    const double xmin2 = std::max(x_lo, min_profile_shift(z2, pa));

    double x1, x2;
    if (center <= 0) {
        x1 = std::max(0.0, xmin1);
        x2 = std::max(-x1, xmin2);
    } else {
        const std::optional<double> sum = shift_sum_for_center(z1, z2, m, center, pa);
        if (!sum)
            return std::nullopt;
        // Half each, then move shift to whichever gear would undercut.
        x1 = std::max(*sum / 2.0, xmin1);
        x2 = *sum - x1;
        if (x2 < xmin2) {
            x2 = xmin2;
            x1 = *sum - x2;
        }
    }
    if (x1 < xmin1 - 1e-9 || x2 < xmin2 - 1e-9 || x1 > x_hi || x2 > x_hi)
        return std::nullopt;

    pinion.profile_shift = x1;
    gear.profile_shift   = x2;
    pinion.tip_reduction = gear.tip_reduction = 0.0;
    gear.helix_angle_deg = -pinion.helix_angle_deg;
    gear.style           = pinion.style;

    GearPair pair;
    pair.center_distance        = center_distance(z1, z2, m, x1 + x2, pa);
    pair.working_pressure_angle = working_pressure_angle(z1, z2, x1 + x2, pa);
    // Keep 0.25 module between each tip and the other gear's root.
    const double clearance = 0.25 * m;
    for (auto [a, b] : {std::pair{&pinion, &gear}, std::pair{&gear, &pinion}}) {
        const GearRadii ra = gear_radii(*a), rb = gear_radii(*b);
        const double    over = ra.tip - (pair.center_distance - rb.root - clearance);
        if (over > 0)
            a->tip_reduction = over;
    }
    pair.pinion = pinion;
    pair.gear   = gear;

    const GearRadii r1 = gear_radii(pinion), r2 = gear_radii(gear);
    const double    alpha = rad(pa);
    pair.contact_ratio    = (std::sqrt(r1.tip * r1.tip - r1.base * r1.base) + std::sqrt(r2.tip * r2.tip - r2.base * r2.base) -
                          pair.center_distance * std::sin(pair.working_pressure_angle)) /
                         (kPi * m * std::cos(alpha));
    if (pair.contact_ratio < 1.1)
        return std::nullopt;
    return pair;
}

std::vector<GearPair> pairs_for_ratio_and_center(const PairRequest &req, size_t max_results)
{
    struct Scored
    {
        GearPair pair;
        double   error;
    };
    std::vector<Scored> found;
    if (req.ratio <= 0 || req.center <= 0)
        return {};
    const double pa = req.base.pressure_angle_deg;
    for (double m : req.modules) {
        // Shifts in [-0.5, 1] per gear move the centre by about -m .. +2m around m (z1 + z2) / 2.
        const int sum_hi = int(std::floor(2.0 * (req.center + 1.0 * m) / m));
        const int sum_lo = std::max(2 * req.min_teeth, int(std::ceil(2.0 * (req.center - 2.0 * m) / m)));
        for (int sum = sum_lo; sum <= sum_hi; ++sum) {
            const double z1f = sum / (1.0 + req.ratio);
            for (int z1 : {int(std::floor(z1f)), int(std::ceil(z1f))}) {
                const int z2 = sum - z1;
                if (z1 < req.min_teeth || z2 < req.min_teeth || z1 > req.max_teeth || z2 > req.max_teeth)
                    continue;
                const double err = std::abs(double(z2) / z1 / req.ratio - 1.0);
                if (err > req.max_ratio_error)
                    continue;
                GearSpec a = req.base, b = req.base;
                a.module = b.module = m;
                a.teeth             = z1;
                b.teeth             = z2;
                if (auto pair = make_pair(a, b, req.center))
                    found.push_back({*pair, err});
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const Scored &l, const Scored &r) {
        if (std::abs(l.error - r.error) > 1e-9)
            return l.error < r.error;
        if (l.pair.pinion.module != r.pair.pinion.module)
            return l.pair.pinion.module > r.pair.pinion.module;
        return l.pair.pinion.teeth < r.pair.pinion.teeth;
    });
    found.erase(std::unique(found.begin(), found.end(),
                            [](const Scored &l, const Scored &r) {
                                return l.pair.pinion.teeth == r.pair.pinion.teeth && l.pair.gear.teeth == r.pair.gear.teeth &&
                                       l.pair.pinion.module == r.pair.pinion.module;
                            }),
                found.end());
    std::vector<GearPair> out;
    for (size_t i = 0; i < found.size() && i < max_results; ++i)
        out.push_back(found[i].pair);
    return out;
}

// --- Strength ----------------------------------------------------------------------------------------------

double lewis_form_factor(const GearSpec &spec_in)
{
    GearSpec spec      = spec_in;
    spec.bore.type     = BoreType::None;
    const GearRadii g  = gear_radii(spec);
    const Cutter    cut(spec);
    const double    shift = spec.profile_shift * spec.module;
    const double    phi_max = roll_limit(spec, g.pitch, g.tip);
    const int       nphi    = 2000;

    // Is a point (gear frame, gap centred on +90 deg) removed by any cutter position?
    auto removed = [&](double x, double y) {
        for (int i = 0; i <= nphi; ++i) {
            const double phi = -phi_max + 2.0 * phi_max * i / nphi;
            const double c = std::cos(phi), s = std::sin(phi);
            const double fx = c * x - s * y, fy = s * x + c * y;
            if (cut.inside(fx + g.pitch * phi, g.pitch + shift - fy))
                return true;
        }
        return false;
    };
    const double centre = kPi / 2.0 + kPi / spec.teeth; // a tooth's centre line
    const double half_pitch = kPi / spec.teeth;
    // Lewis: load at the tip on the centre line; the weakest section minimises t^2 / l.
    double best = 1e30;
    const int levels = 120;
    for (int i = 0; i < levels; ++i) {
        const double r = g.root + 1e-4 + (g.tip - g.root) * i / levels;
        if (removed(r * std::cos(centre), r * std::sin(centre)))
            continue;
        double lo = 0.0, hi = half_pitch;
        for (int k = 0; k < 32; ++k) {
            const double mid = 0.5 * (lo + hi);
            const double a   = centre - mid;
            (removed(r * std::cos(a), r * std::sin(a)) ? hi : lo) = mid;
        }
        if (lo >= half_pitch - 1e-9)
            continue; // the root circle itself: no tooth section here
        const double x = r * std::cos(lo), y = r * std::sin(lo);
        const double l = g.tip - x;
        if (l > 1e-9)
            best = std::min(best, (2.0 * y) * (2.0 * y) / (6.0 * l * spec.module));
    }
    return best < 1e29 ? best : 0.0;
}

double tooth_break_force(const GearSpec &spec, double bending_strength_mpa)
{
    return bending_strength_mpa * spec.face_width * spec.module * lewis_form_factor(spec);
}

} // namespace Slic3r::Gears
