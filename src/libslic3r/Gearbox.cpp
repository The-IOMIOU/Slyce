// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Gearbox.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <functional>
#include <utility>

#include "ClipperUtils.hpp"
#include "ExPolygon.hpp"
#include "Polygon.hpp"
#include "TriangleMesh.hpp"
#include "libslic3r.h"

namespace Slic3r::Gears {

namespace {

constexpr double kPi = 3.14159265358979323846;

Point pt(double x, double y) { return Point(scaled<coord_t>(x), scaled<coord_t>(y)); }

Polygon circle(const Vec2d &c, double r)
{
    const int n = std::clamp(int(std::ceil(2.0 * kPi * r / 0.1)), 24, 1024);
    Polygon   p;
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * kPi * i / n;
        p.points.emplace_back(pt(c.x() + r * std::cos(a), c.y() + r * std::sin(a)));
    }
    return p;
}

Polygon rect(const BoundingBoxf &b)
{
    return Polygon({pt(b.min.x(), b.min.y()), pt(b.max.x(), b.min.y()), pt(b.max.x(), b.max.y()), pt(b.min.x(), b.max.y())});
}

BoundingBoxf grown(BoundingBoxf b, double d)
{
    b.min -= Vec2d(d, d);
    b.max += Vec2d(d, d);
    return b;
}

ExPolygon largest(ExPolygons polys)
{
    if (polys.empty())
        return {};
    return std::move(*std::max_element(polys.begin(), polys.end(), [](const ExPolygon &a, const ExPolygon &b) { return a.area() < b.area(); }));
}

ExPolygon ring(const Vec2d &c, double r_out, double r_in) { return largest(diff_ex(Polygons{circle(c, r_out)}, Polygons{circle(c, r_in)})); }

// Mirror in y; the lid is built upside down and turned over about X for assembly.
Polygon mirrored_y(Polygon p)
{
    for (Point &q : p.points)
        q.y() = -q.y();
    p.reverse();
    return p;
}

Transform3d translation(const Vec3d &v)
{
    Transform3d t = Transform3d::Identity();
    t.translate(v);
    return t;
}

void rotate_z(indexed_triangle_set &its, double angle)
{
    Transform3d t = Transform3d::Identity();
    t.rotate(Eigen::AngleAxisd(angle, Vec3d::UnitZ()));
    its_transform(its, t);
}

// Tooth counts for one stage: driver z1, driven z2, ratio z2 / z1 close to target, small gears first.
std::vector<std::pair<int, int>> stage_candidates(double target, const GearboxRequest &req, size_t keep)
{
    struct C
    {
        int    z1, z2;
        double err;
    };
    std::vector<C> c;
    const int      span = 16;
    if (target >= 1.0) {
        for (int z1 = req.min_teeth; z1 <= std::min(req.max_teeth, req.min_teeth + span); ++z1) {
            const int z2 = int(std::lround(z1 * target));
            if (z2 >= req.min_teeth && z2 <= req.max_teeth)
                c.push_back({z1, z2, std::abs(double(z2) / z1 / target - 1.0)});
        }
    } else {
        for (int z2 = req.min_teeth; z2 <= std::min(req.max_teeth, req.min_teeth + span); ++z2) {
            const int z1 = int(std::lround(z2 / target));
            if (z1 >= req.min_teeth && z1 <= req.max_teeth)
                c.push_back({z1, z2, std::abs(double(z2) / z1 / target - 1.0)});
        }
    }
    std::sort(c.begin(), c.end(), [](const C &a, const C &b) {
        if (std::abs(a.err - b.err) > 1e-12)
            return a.err < b.err;
        return a.z1 + a.z2 < b.z1 + b.z2;
    });
    std::vector<std::pair<int, int>> out;
    for (const C &x : c) {
        // Same ratio with more teeth is only a bigger gearbox, unless the shafts must land on a grid: then the
        // bigger pair may be the one whose centre distance fits a grid spacing.
        const bool dup = req.grid <= 0 && std::any_of(out.begin(), out.end(), [&](auto &o) { return o.second * x.z1 == o.first * x.z2; });
        if (!dup)
            out.emplace_back(x.z1, x.z2);
        if (out.size() >= keep)
            break;
    }
    return out;
}

struct Train
{
    std::vector<std::pair<int, int>> teeth;
    double                           error;
    int                              total;
};

void search_trains(const GearboxRequest &req, int n, double remaining, std::vector<std::pair<int, int>> &chosen, std::vector<Train> &out)
{
    const int left = n - int(chosen.size());
    if (left == 0) {
        double r     = 1.0;
        int    total = 0;
        for (auto [a, b] : chosen) {
            r *= double(b) / a;
            total += a + b;
        }
        out.push_back({chosen, std::abs(r / req.ratio - 1.0), total});
        return;
    }
    const double lo     = 1.0 / req.max_stage_ratio, hi = req.max_stage_ratio;
    const double target = std::clamp(std::pow(remaining, 1.0 / left), lo, hi);
    for (auto zz : stage_candidates(target, req, 5)) {
        chosen.push_back(zz);
        search_trains(req, n, remaining * zz.first / double(zz.second), chosen, out);
        chosen.pop_back();
    }
}

// One way to place a stage: the pair cut for a centre distance and the directions it may take.
struct StageOption
{
    GearPair           pair;
    std::vector<Vec2d> offsets; // driver -> driven, mm
};

GearSpec base_spec(const GearboxRequest &req)
{
    GearSpec s;
    s.module             = req.module;
    s.pressure_angle_deg = req.pressure_angle_deg;
    s.backlash           = req.backlash;
    s.face_width         = req.face_width;
    s.style              = req.style;
    s.helix_angle_deg    = req.helix_angle_deg;
    return s;
}

std::vector<StageOption> stage_options(const GearboxRequest &req, int z1, int z2, double prev_dir)
{
    GearSpec a = base_spec(req), b = base_spec(req);
    a.teeth    = z1;
    b.teeth    = z2;
    std::vector<StageOption> out;
    if (req.grid <= 0) {
        auto pair = make_pair(a, b);
        if (!pair)
            return out;
        StageOption o{*pair, {}};
        // Straight on first, then turning more and more.
        for (int k = 0; k <= 6; ++k)
            for (int sgn : {1, -1}) {
                if (k == 0 && sgn < 0)
                    continue;
                const double ang = prev_dir + sgn * k * kPi / 6.0;
                o.offsets.emplace_back(pair->center_distance * std::cos(ang), pair->center_distance * std::sin(ang));
            }
        out.push_back(std::move(o));
        return out;
    }
    // Grid: every grid vector whose length a shifted pair can mesh at.
    const double a0 = 0.5 * req.module * (z1 + z2);
    const int    k  = int(std::ceil((a0 + 2.0 * req.module) / req.grid));
    std::vector<std::pair<double, Vec2d>> vectors;
    for (int i = -k; i <= k; ++i)
        for (int j = -k; j <= k; ++j) {
            const double d = req.grid * std::hypot(i, j);
            if (d >= a0 - 1.0 * req.module && d <= a0 + 2.0 * req.module)
                vectors.emplace_back(d, Vec2d(req.grid * i, req.grid * j));
        }
    std::sort(vectors.begin(), vectors.end(), [&](auto &l, auto &r) {
        if (std::abs(l.first - r.first) > 1e-9)
            return std::abs(l.first - a0) < std::abs(r.first - a0);
        auto turn = [&](const Vec2d &v) { return std::abs(std::remainder(std::atan2(v.y(), v.x()) - prev_dir, 2.0 * kPi)); };
        return turn(l.second) < turn(r.second);
    });
    for (size_t i = 0; i < vectors.size();) {
        const double d = vectors[i].first;
        size_t       j = i;
        StageOption  o;
        while (j < vectors.size() && std::abs(vectors[j].first - d) < 1e-9)
            o.offsets.push_back(vectors[j++].second);
        if (auto pair = make_pair(a, b, d)) {
            o.pair = *pair;
            out.push_back(std::move(o));
        }
        i = j;
    }
    return out;
}

struct Layout
{
    std::vector<Vec2d>    shafts;
    std::vector<GearPair> pairs;
};

class Placer
{
public:
    Placer(const GearboxRequest &req, const std::vector<std::pair<int, int>> &teeth) : m_req(req), m_teeth(teeth)
    {
        m_hub_free  = 0.5 * (req.shaft_diameter + req.fit_free) + req.hub_wall;
        m_hub_motor = 0.5 * (req.motor_bore.shaft_diameter + req.motor_bore.fit_clearance) + req.hub_wall;
    }

    std::optional<Layout> run()
    {
        m_layout.shafts = {Vec2d::Zero()};
        m_layout.pairs.clear();
        m_tries = 0;
        if (place(0, 0.0))
            return m_layout;
        return std::nullopt;
    }

private:
    double hub(int shaft) const { return shaft == 0 ? m_hub_motor : m_hub_free; }

    // Every gear placed so far must clear every other shaft's hub or spacer, except the shaft it meshes with.
    bool clear() const
    {
        constexpr double gap = 0.8;
        for (size_t s = 0; s < m_layout.pairs.size(); ++s) {
            const GearPair &p = m_layout.pairs[s];
            const std::pair<int, double> gears[2] = {{int(s), gear_radii(p.pinion).tip}, {int(s) + 1, gear_radii(p.gear).tip}};
            for (auto [own, tip] : gears)
                for (int other = 0; other < int(m_layout.shafts.size()); ++other) {
                    if (other == int(s) || other == int(s) + 1)
                        continue; // its own shaft, or the mate it meshes with on this layer
                    if ((m_layout.shafts[own] - m_layout.shafts[other]).norm() < tip + hub(other) + gap)
                        return false;
                }
        }
        return true;
    }

    bool place(size_t stage, double prev_dir)
    {
        if (stage == m_teeth.size())
            return true;
        if (++m_tries > 20000)
            return false;
        for (const StageOption &opt : stage_options(m_req, m_teeth[stage].first, m_teeth[stage].second, prev_dir)) {
            for (const Vec2d &off : opt.offsets) {
                m_layout.shafts.push_back(m_layout.shafts[stage] + off);
                m_layout.pairs.push_back(opt.pair);
                if (clear() && place(stage + 1, std::atan2(off.y(), off.x())))
                    return true;
                m_layout.shafts.pop_back();
                m_layout.pairs.pop_back();
            }
        }
        return false;
    }

    const GearboxRequest                   &m_req;
    const std::vector<std::pair<int, int>> &m_teeth;
    double                                  m_hub_free, m_hub_motor;
    Layout                                  m_layout;
    int                                     m_tries = 0;
};

} // namespace

TorqueReport estimate_torque(const std::vector<GearPair> &stages, const MotorSpec &motor, double eta, double strength)
{
    TorqueReport r;
    const int    n = int(stages.size());
    r.ratio        = 1.0;
    for (const GearPair &p : stages)
        r.ratio *= p.ratio();
    r.efficiency                  = std::pow(eta, n);
    r.output_no_load_rpm          = motor.no_load_rpm / r.ratio;
    r.output_stall_torque_nm      = motor.stall_torque_nm * r.ratio * r.efficiency;
    r.output_peak_power_torque_nm = 0.5 * r.output_stall_torque_nm;
    r.output_peak_power_rpm       = 0.5 * r.output_no_load_rpm;
    r.output_peak_power_w         = r.output_peak_power_torque_nm * r.output_peak_power_rpm * 2.0 * kPi / 60.0;

    double driver_torque = motor.stall_torque_nm;
    r.break_output_torque_nm = 1e300;
    for (int i = 0; i < n; ++i) {
        const GearPair &p = stages[i];
        StageTorque     st;
        st.driver_torque_nm = driver_torque;
        st.pinion_lewis_y   = lewis_form_factor(p.pinion);
        st.gear_lewis_y     = lewis_form_factor(p.gear);
        const double b      = std::min(p.pinion.face_width, p.gear.face_width);
        st.break_force_n    = strength * b * p.pinion.module * std::min(st.pinion_lewis_y, st.gear_lewis_y);
        // Torque on the driver at that force (working pitch radius, mm -> m), carried on to the output.
        const double r_w   = p.center_distance * p.pinion.teeth / double(p.pinion.teeth + p.gear.teeth);
        double       t_out = st.break_force_n * r_w / 1000.0;
        for (int j = i; j < n; ++j)
            t_out *= stages[j].ratio() * eta;
        st.break_output_torque_nm = t_out;
        if (t_out < r.break_output_torque_nm) {
            r.break_output_torque_nm = t_out;
            r.weakest_stage          = i;
        }
        r.stages.push_back(st);
        driver_torque *= p.ratio() * eta;
    }
    if (n == 0)
        r.break_output_torque_nm = 0;
    r.safety_factor = r.output_stall_torque_nm > 0 ? r.break_output_torque_nm / r.output_stall_torque_nm : 0;
    return r;
}

GearboxDesign design_gearbox(const GearboxRequest &req)
{
    GearboxDesign d;
    if (req.ratio <= 0 || req.module <= 0 || req.face_width <= 0 || req.max_stage_ratio <= 1.0 || req.min_teeth < 6 ||
        req.max_teeth < req.min_teeth || req.shaft_diameter <= 0)
        return d;

    // The fewest stages that keep each stage within the limit.
    const int n = std::clamp(int(std::ceil(std::abs(std::log(req.ratio)) / std::log(req.max_stage_ratio) - 1e-9)), 1, 6);
    std::vector<Train>               trains;
    std::vector<std::pair<int, int>> chosen;
    search_trains(req, n, req.ratio, chosen, trains);
    std::sort(trains.begin(), trains.end(), [](const Train &a, const Train &b) {
        if (std::abs(a.error - b.error) > 1e-9)
            return a.error < b.error;
        return a.total < b.total;
    });
    if (trains.empty()) {
        d.problem = GearboxProblem::NoTeethCombination;
        return d;
    }

    // Hubs and spacers must fit inside the pinions' roots.
    const double bore_free  = 0.5 * (req.shaft_diameter + req.fit_free);
    const double hub_r      = bore_free + req.hub_wall;
    const double motor_bore = 0.5 * (req.motor_bore.shaft_diameter + req.motor_bore.fit_clearance);
    auto         shafts_fit = [&](const std::vector<GearPair> &pairs) {
        for (size_t s = 0; s < pairs.size(); ++s) {
            const double root = gear_radii(pairs[s].pinion).root;
            if (s == 0 ? root - motor_bore < 0.8 : root - hub_r < 0.3)
                return false;
        }
        return true;
    };

    std::optional<Layout> layout;
    bool                  any_fit = false;
    for (size_t i = 0; i < trains.size() && i < 200 && !layout; ++i) {
        // Quick look with standard centres before trying to place anything.
        std::vector<GearPair> pairs;
        for (auto [z1, z2] : trains[i].teeth) {
            GearSpec a = base_spec(req), b = base_spec(req);
            a.teeth = z1;
            b.teeth = z2;
            if (auto p = make_pair(a, b))
                pairs.push_back(*p);
        }
        if (pairs.size() != trains[i].teeth.size() || !shafts_fit(pairs))
            continue;
        any_fit = true;
        layout  = Placer(req, trains[i].teeth).run();
        if (layout && !shafts_fit(layout->pairs))
            layout.reset();
    }
    if (!layout) {
        d.problem = any_fit ? GearboxProblem::NoLayout : GearboxProblem::ShaftTooBigForPinion;
        return d;
    }

    const int    stages = int(layout->pairs.size());
    const double b      = req.face_width;
    const double f      = req.floor_thickness;
    const double ax     = req.axial_clearance;
    auto         z0     = [&](int layer) { return ax + layer * (b + req.layer_gap); };
    d.shafts            = layout->shafts;
    d.inner_height      = 2.0 * ax + stages * b + (stages - 1) * req.layer_gap;
    const double H      = d.inner_height;
    d.ratio             = 1.0;
    for (int s = 0; s < stages; ++s) {
        d.stages.push_back({layout->pairs[s], s, s + 1, s});
        d.ratio *= layout->pairs[s].ratio();
    }

    // The inside of the box: every gear and hub, plus clearance and room for the lid's lip.
    BoundingBoxf inner;
    for (const GearboxStage &st : d.stages) {
        for (auto [shaft, spec] : {std::pair{st.driver_shaft, &st.pair.pinion}, std::pair{st.driven_shaft, &st.pair.gear}}) {
            const double r = gear_radii(*spec).tip;
            inner.merge(d.shafts[shaft] - Vec2d(r, r));
            inner.merge(d.shafts[shaft] + Vec2d(r, r));
        }
    }
    d.inner = grown(inner, req.wall_clearance + req.lip_clearance + req.lip_thickness);

    // Phases: a driver has a tooth pointing at its mate; the mate has a gap there.
    std::vector<double> dir(stages), driven_rot(stages);
    for (int s = 0; s < stages; ++s) {
        const Vec2d v = d.shafts[s + 1] - d.shafts[s];
        dir[s]        = std::atan2(v.y(), v.x());
        driven_rot[s] = dir[s] + kPi + kPi / d.stages[s].pair.gear.teeth;
    }

    auto gear_with_bore = [](GearSpec spec, BoreType type, double shaft, double fit) {
        spec.bore                = Bore{};
        spec.bore.type           = type;
        spec.bore.shaft_diameter = shaft;
        spec.bore.fit_clearance  = fit;
        return gear_mesh(spec);
    };
    auto spacer = [&](int shaft, double z_from, double z_to) {
        if (z_to - z_from < 0.4)
            return;
        GearboxPart p{GearboxPart::Kind::Spacer, shaft, extrude_section(ring(Vec2d::Zero(), hub_r, bore_free), z_to - z_from),
                      translation(Vec3d(d.shafts[shaft].x(), d.shafts[shaft].y(), f + z_from))};
        d.parts.push_back(std::move(p));
    };

    // Motor pinion, pressed on the motor's shaft.
    {
        GearSpec spec = d.stages[0].pair.pinion;
        spec.bore     = req.motor_bore;
        Transform3d t = translation(Vec3d(d.shafts[0].x(), d.shafts[0].y(), f + z0(0)));
        t.rotate(Eigen::AngleAxisd(dir[0], Vec3d::UnitZ()));
        d.parts.push_back({GearboxPart::Kind::MotorPinion, 0, gear_mesh(spec), t});
    }
    // Middle shafts: the driven gear of one stage fused to the next pinion through a short hub.
    for (int s = 1; s < stages; ++s) {
        indexed_triangle_set mesh = gear_with_bore(d.stages[s - 1].pair.gear, BoreType::Round, req.shaft_diameter, req.fit_free);
        if (req.layer_gap > 0) {
            indexed_triangle_set h = extrude_section(ring(Vec2d::Zero(), hub_r, bore_free), req.layer_gap);
            its_translate(h, Vec3f(0.f, 0.f, float(b)));
            its_merge(mesh, h);
        }
        indexed_triangle_set pinion = gear_with_bore(d.stages[s].pair.pinion, BoreType::Round, req.shaft_diameter, req.fit_free);
        rotate_z(pinion, dir[s] - driven_rot[s - 1]);
        its_translate(pinion, Vec3f(0.f, 0.f, float(b + req.layer_gap)));
        its_merge(mesh, pinion);
        Transform3d t = translation(Vec3d(d.shafts[s].x(), d.shafts[s].y(), f + z0(s - 1)));
        t.rotate(Eigen::AngleAxisd(driven_rot[s - 1], Vec3d::UnitZ()));
        d.parts.push_back({GearboxPart::Kind::CompoundGear, s, std::move(mesh), t});
        spacer(s, 0.0, z0(s - 1) - ax);
        spacer(s, z0(s) + b + ax, H);
    }
    // Output gear, pressed on the output shaft.
    {
        Transform3d t = translation(Vec3d(d.shafts[stages].x(), d.shafts[stages].y(), f + z0(stages - 1)));
        t.rotate(Eigen::AngleAxisd(driven_rot[stages - 1], Vec3d::UnitZ()));
        d.parts.push_back({GearboxPart::Kind::OutputGear, stages,
                           gear_with_bore(d.stages[stages - 1].pair.gear, BoreType::Round, req.shaft_diameter, req.fit_press), t});
        spacer(stages, 0.0, z0(stages - 1) - ax);
    }

    // Holes in the floor and the lid.
    const BoundingBoxf outer = grown(d.inner, req.wall);
    auto               shaft_holes = [&](bool floor) {
        Polygons holes;
        const double motor_hole = req.motor_hole_diameter > 0 ? req.motor_hole_diameter : req.motor_bore.shaft_diameter + 1.0;
        holes.push_back(circle(d.shafts[0], 0.5 * motor_hole));
        if (floor)
            for (const Vec2d &sc : req.motor_screws)
                holes.push_back(circle(d.shafts[0] + sc, 0.5 * req.motor_screw_diameter));
        for (int s = 1; s < stages; ++s)
            holes.push_back(circle(d.shafts[s], 0.5 * (req.shaft_diameter + req.fit_press)));
        holes.push_back(circle(d.shafts[stages], 0.5 * (req.shaft_diameter + req.fit_free)));
        return holes;
    };

    // Base: floor with flange and mounting holes, walls on top.
    {
        const BoundingBoxf floor_box = grown(outer, std::max(0.0, req.flange));
        Polygons           holes     = shaft_holes(true);
        if (req.flange >= req.mount_hole_diameter + 2.0) {
            const double i = 0.5 * req.flange;
            for (const Vec2d &c : {Vec2d(floor_box.min.x() + i, floor_box.min.y() + i), Vec2d(floor_box.max.x() - i, floor_box.min.y() + i),
                                   Vec2d(floor_box.max.x() - i, floor_box.max.y() - i), Vec2d(floor_box.min.x() + i, floor_box.max.y() - i)})
                holes.push_back(circle(c, 0.5 * req.mount_hole_diameter));
        }
        indexed_triangle_set mesh  = extrude_section(largest(diff_ex(Polygons{rect(floor_box)}, holes)), f);
        indexed_triangle_set walls = extrude_section(largest(diff_ex(Polygons{rect(outer)}, Polygons{rect(d.inner)})), H);
        its_translate(walls, Vec3f(0.f, 0.f, float(f)));
        its_merge(mesh, walls);
        d.parts.push_back({GearboxPart::Kind::Base, -1, std::move(mesh), Transform3d::Identity()});
    }
    // Lid: built upside down (plate on the bed, lip up) and mirrored in y, so that turning it over about X puts
    // every hole back over its shaft.
    {
        Polygons holes;
        for (Polygon &h : shaft_holes(false))
            holes.push_back(mirrored_y(std::move(h)));
        indexed_triangle_set mesh = extrude_section(largest(diff_ex(Polygons{mirrored_y(rect(outer))}, holes)), f);
        const BoundingBoxf   lip_out = grown(d.inner, -req.lip_clearance);
        const BoundingBoxf   lip_in  = grown(d.inner, -req.lip_clearance - req.lip_thickness);
        indexed_triangle_set lip =
            extrude_section(largest(diff_ex(Polygons{mirrored_y(rect(lip_out))}, Polygons{mirrored_y(rect(lip_in))})), req.lip_height);
        its_translate(lip, Vec3f(0.f, 0.f, float(f)));
        its_merge(mesh, lip);
        Transform3d t = translation(Vec3d(0, 0, 2.0 * f + H));
        t.rotate(Eigen::AngleAxisd(kPi, Vec3d::UnitX()));
        d.parts.push_back({GearboxPart::Kind::Lid, -1, std::move(mesh), t});
    }

    // its_merge appends faces without their per-face properties.
    for (GearboxPart &p : d.parts)
        p.mesh.properties.resize(p.mesh.indices.size());

    std::vector<GearPair> pairs;
    for (const GearboxStage &st : d.stages)
        pairs.push_back(st.pair);
    d.torque  = estimate_torque(pairs, req.motor, req.efficiency_per_stage, req.bending_strength_mpa);
    d.problem = GearboxProblem::None;
    return d;
}

} // namespace Slic3r::Gears
