// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "SettingsWindow.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <utility>

#include <boost/any.hpp>

#include <wx/app.h>
#include <wx/dcbuffer.h>
#include <wx/evtloop.h>
#include <wx/dcgraph.h>
#include <wx/graphics.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/wupdlock.h>

#include "libslic3r/AppConfig.hpp"
#include "libslic3r/Config.hpp"
#include "libslic3r/Model.hpp"
#include "libslic3r/Preset.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "slic3r/GUI/GUI.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/GUI_ObjectList.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/OptionsGroup.hpp"
#include "slic3r/GUI/Plater.hpp"
#include "slic3r/GUI/Tab.hpp"
#include "slic3r/GUI/Widgets/CheckBox.hpp"
#include "slic3r/GUI/Widgets/ComboBox.hpp"
#include "slic3r/GUI/Widgets/Label.hpp"
#include "slic3r/GUI/Widgets/LabeledStaticBox.hpp"
#include "slic3r/GUI/Widgets/StateColor.hpp"
#include "slic3r/GUI/Widgets/TextInput.hpp"
#include "slic3r/GUI/format.hpp"
#include "ProcessConfig.hpp"
#include "Theme.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {

constexpr const char* MODE_KEY = "slyce_settings_mode";

// ---- What the tabs hold (Settings.dc.html). Keys the process preset does not have are skipped. ----

struct GroupDef { const char* title; std::vector<std::string> keys; };
struct TabDef   { const char* id; const char* label; std::vector<GroupDef> groups; };

const std::vector<TabDef>& tab_defs()
{
    static const std::vector<TabDef> defs {
        { "Quality", L("Quality"), {
            { L("Layer height"), { "layer_height", "initial_layer_print_height" } },
            { L("Line width"), { "line_width", "initial_layer_line_width", "outer_wall_line_width", "inner_wall_line_width",
                                 "top_surface_line_width", "sparse_infill_line_width" } },
            { L("Seam"), { "seam_position", "seam_slope_type", "seam_gap", "wipe_on_loops" } },
            { L("Precision"), { "slice_closing_radius", "resolution", "enable_arc_fitting", "xy_hole_compensation",
                                "elefant_foot_compensation", "wall_generator" } },
            { L("Ironing"), { "ironing_type", "ironing_pattern" } } } },
        { "Strength", L("Strength"), {
            { L("Walls"), { "wall_loops", "detect_thin_wall", "alternate_extra_wall", "wall_sequence" } },
            { L("Top and bottom shells"), { "top_surface_pattern", "top_shell_layers", "top_shell_thickness",
                                            "bottom_surface_pattern", "bottom_shell_layers", "bottom_shell_thickness" } },
            { L("Sparse infill"), { "sparse_infill_density", "infill_direction", "infill_anchor",
                                    "internal_solid_infill_pattern", "infill_combination" } } } },
        { "Speed", L("Speed"), {
            { L("First layer"), { "initial_layer_speed", "initial_layer_infill_speed" } },
            { L("Other layers"), { "outer_wall_speed", "inner_wall_speed", "sparse_infill_speed", "internal_solid_infill_speed",
                                   "top_surface_speed", "gap_infill_speed" } },
            { L("Travel and acceleration"), { "travel_speed", "default_acceleration", "outer_wall_acceleration",
                                              "top_surface_acceleration", "initial_layer_acceleration", "enable_overhang_speed" } } } },
        { "Support", L("Support"), {
            { L("Support"), { "enable_support", "support_type", "support_style", "support_threshold_angle", "support_on_build_plate_only" } },
            { L("Raft"), { "raft_layers", "raft_contact_distance", "raft_expansion", "raft_first_layer_density" } },
            { L("Advanced"), { "support_top_z_distance", "support_bottom_z_distance", "support_interface_top_layers",
                               "support_interface_pattern" } } } },
        { "Adhesion", L("Adhesion"), {
            { L("Brim"), { "brim_type", "brim_width", "brim_object_gap" } },
            { L("Skirt"), { "skirt_loops", "skirt_distance", "skirt_height", "draft_shield" } } } },
        { "Styles", L("Styles"), {
            { L("Print style"), { "spiral_mode", "fuzzy_skin", "fuzzy_skin_thickness", "fuzzy_skin_point_distance" } },
            { L("Overhangs"), { "make_overhang_printable" } } } },
        { "Multimaterial", L("Multimaterial"), {
            { L("Prime tower"), { "enable_prime_tower", "prime_tower_width", "prime_volume", "prime_tower_brim_width" } },
            { L("Filament per feature"), { "outer_wall_filament_id", "inner_wall_filament_id", "sparse_infill_filament_id",
                                           "solid_infill_filament_id", "support_filament" } } } },
        { "Others", L("Others"), {
            { L("G-code output"), { "exclude_object", "reduce_infill_retraction", "filename_format" } },
            { L("Post-processing"), { "post_process", "notes" } } } },
    };
    return defs;
}

// Tab of a setting that no tab lists by name, from its category in PrintConfig. Shown in Expert mode.
size_t tab_for_category(const std::string& category)
{
    static const std::map<std::string, size_t> map { { "Quality", 0 }, { "Strength", 1 }, { "Speed", 2 }, { "Support", 3 },
                                                     { "Multimaterial", 6 }, { "Flush options", 6 }, { "Extruders", 6 } };
    auto it = map.find(category);
    return it != map.end() ? it->second : 7;
}

// Per tab: the process settings no group lists, sorted by label.
const std::vector<std::vector<std::string>>& remaining_keys()
{
    static const std::vector<std::vector<std::string>> out = [] {
        std::set<std::string> listed { "sparse_infill_pattern" }; // shown as tiles
        for (const TabDef& t : tab_defs())
            for (const GroupDef& g : t.groups)
                listed.insert(g.keys.begin(), g.keys.end());
        std::vector<std::vector<std::string>> rest(tab_defs().size());
        for (const std::string& key : Preset::print_options()) {
            const ConfigOptionDef* def = print_config_def.get(key);
            if (def == nullptr || def->label.empty() || listed.count(key) || def->mode > comExpert || def->gui_type == ConfigOptionDef::GUIType::legend)
                continue;
            rest[tab_for_category(def->category)].push_back(key);
        }
        for (auto& keys : rest)
            std::sort(keys.begin(), keys.end(), [](const std::string& a, const std::string& b) {
                return print_config_def.get(a)->label < print_config_def.get(b)->label;
            });
        return rest;
    }();
    return out;
}

// ---- Infill tiles: the engine's sparse patterns with the mockup's icon (SVG path, 44 x 26) and a note. ----

struct PatternInfo { const char* path; const char* note; };

const std::map<std::string, PatternInfo>& pattern_info()
{
    static const std::string diag  = "M0 26L26 0M10 26L36 0M20 26L44 2";
    static const std::string cross = "M0 0l26 26M10 0l26 26M20 0l24 24";
    static const std::string hex   = "M2 9l5-4h8l5 4-5 4H7zM22 9l5-4h8l5 4-5 4h-8zM12 17l5-4h8l5 4-5 4h-8z";
    static const std::string wave  = "M0 13c6-10 10-10 16 0s10 10 16 0 10-10 12-4M0 5c6-6 10 6 16 0s10-6 16 0 10 6 12 0"
                                     "M0 21c6-6 10 6 16 0s10-6 16 0 10 6 12 0";
    static const std::string s_cubic    = diag + cross;
    static const std::string s_adaptive = diag + "M30 0l14 14";
    static const std::string s_3dhex    = hex + "M2 22h40";
    static const std::map<std::string, PatternInfo> map {
        { "honeycomb", { hex.c_str(), L("Strong in every direction in the layer plane; slower to print than grid.") } },
        { "grid", { "M0 6h44M0 13h44M0 20h44M8 0v26M18 0v26M28 0v26M38 0v26", L("Fast and stiff; the usual default.") } },
        { "gyroid", { wave.c_str(), L("Even strength in all directions; good for flexible filaments.") } },
        { "cubic", { s_cubic.c_str(), L("Strong 3D lattice, prints quickly.") } },
        { "adaptivecubic", { s_adaptive.c_str(), L("Denser near walls, sparse inside: saves filament.") } },
        { "quartercubic", { diag.c_str(), L("A lighter cubic variant.") } },
        { "supportcubic", { "M0 26L26 0M10 26L36 0", L("Only where the top surface needs support.") } },
        { "lightning", { "M22 26V14l-8-8M22 14l8-6M14 6l-6-6M30 8l8-8M14 6l4-6", L("Minimal: only supports the top. Fastest, weakest.") } },
        { "triangles", { "M0 26L22 0L44 26M0 13h44M11 26L22 13L33 26", L("Rigid in-plane triangles.") } },
        { "tri-hexagon", { "M0 26L22 0L44 26M22 26L0 0M44 0L22 26M0 13h44", L("Stars of triangles and hexagons.") } },
        { "3dhoneycomb", { s_3dhex.c_str(), L("Honeycomb that changes with height.") } },
        { "lateral-honeycomb", { "M0 6l8 7-8 7M14 6l8 7-8 7M28 6l8 7-8 7", L("Honeycomb turned sideways.") } },
        { "lateral-lattice", { "M0 0l22 26 22-26M0 26l22-26 22 26", L("Sideways lattice.") } },
        { "crosshatch", { "M0 4h44M0 10h44M0 16h44M0 22h44M6 0v26M20 0v26M34 0v26", L("Alternating hatched layers.") } },
        { "tpmsd", { "M0 13c11-12 11 12 22 0s11 12 22 0M11 0c-12 11 12 11 0 22", L("Triply periodic minimal surface (diamond).") } },
        { "tpmsfk", { "M0 13c11-12 11 12 22 0s11 12 22 0M33 0c-12 11 12 11 0 22", L("Triply periodic minimal surface (Fischer-Koch).") } },
        { "rectilinear", { "M0 4h44M0 10h44M0 16h44M0 22h44", L("Parallel lines, alternating direction each layer.") } },
        { "alignedrectilinear", { "M0 4h44M0 10h44M0 16h44M0 22h44M0 4v18", L("Parallel lines, same direction every layer.") } },
        { "line", { "M0 4h44M0 13h44M0 22h44", L("Single lines, light.") } },
        { "zigzag", { "M0 20l8-14 8 14 8-14 8 14 8-14 4 7", L("Continuous zig-zag.") } },
        { "crosszag", { "M0 20l8-14 8 14 8-14 8 14 8-14M0 6l8 14 8-14 8 14 8-14 8 14", L("Crossed zig-zags.") } },
        { "lockedzag", { "M0 20l8-14 8 14 8-14 8 14 8-14M0 13h44", L("Interlocked zig-zags.") } },
        { "concentric", { "M3 3h38v20H3zM9 8h26v10H9zM15 12h14v2H15z", L("Follows the outline.") } },
        { "spiralinset", { "M3 3h38v20H9V9h26v8H15v-2", L("Spirals inward from the outline.") } },
        { "hilbertcurve", { "M4 22V14h8v8h8V4H4M28 22V4h12v18", L("Space-filling curve; decorative.") } },
        { "archimedeanchords", { "M22 13c0-3 4-3 4 0s-4 6-8 0 4-10 12-4 2 14-8 14-14-6-12-12", L("Spiral arcs; decorative.") } },
        { "octagramspiral", { "M22 3l5 7 9-1-5 8 5 8-9-1-5 7-5-7-9 1 5-8-5-8 9 1z", L("Star spiral; decorative.") } },
    };
    return map;
}

// The subset of SVG path syntax the icons use: M L H V C S Z, absolute and relative, implicit repeats.
wxGraphicsPath parse_path(wxGraphicsContext& gc, const std::string& d, double sx, double sy, double ox, double oy)
{
    wxGraphicsPath path = gc.CreatePath();
    size_t i = 0;
    auto skip = [&] { while (i < d.size() && (d[i] == ' ' || d[i] == ',')) ++i; };
    auto number = [&](double& v) {
        skip();
        if (i >= d.size() || !(std::isdigit((unsigned char)d[i]) || d[i] == '-' || d[i] == '.'))
            return false;
        char* end = nullptr;
        v = std::strtod(d.c_str() + i, &end);
        i = size_t(end - d.c_str());
        return true;
    };
    double cx = 0, cy = 0, sx0 = 0, sy0 = 0, lc2x = 0, lc2y = 0;
    char   cmd = 0, last = 0;
    auto map_pt = [&](double x, double y) { return wxPoint2DDouble(ox + x * sx, oy + y * sy); };
    while (true) {
        skip();
        if (i >= d.size())
            break;
        if (std::isalpha((unsigned char)d[i]))
            cmd = d[i++];
        const bool rel = std::islower((unsigned char)cmd) != 0;
        const char c   = char(std::toupper((unsigned char)cmd));
        double a, b, c1, c2, c3, c4;
        if (c == 'Z') {
            path.CloseSubpath();
            cx = sx0, cy = sy0;
            last = 'Z';
            continue;
        }
        if (c == 'M' && number(a) && number(b)) {
            cx = rel ? cx + a : a, cy = rel ? cy + b : b;
            sx0 = cx, sy0 = cy;
            path.MoveToPoint(map_pt(cx, cy));
            cmd  = rel ? 'l' : 'L'; // later pairs are line-tos
            last = 'M';
        } else if (c == 'L' && number(a) && number(b)) {
            cx = rel ? cx + a : a, cy = rel ? cy + b : b;
            path.AddLineToPoint(map_pt(cx, cy));
            last = 'L';
        } else if (c == 'H' && number(a)) {
            cx = rel ? cx + a : a;
            path.AddLineToPoint(map_pt(cx, cy));
            last = 'H';
        } else if (c == 'V' && number(a)) {
            cy = rel ? cy + a : a;
            path.AddLineToPoint(map_pt(cx, cy));
            last = 'V';
        } else if (c == 'C' && number(a) && number(b) && number(c1) && number(c2) && number(c3) && number(c4)) {
            const double x1 = rel ? cx + a : a, y1 = rel ? cy + b : b, x2 = rel ? cx + c1 : c1, y2 = rel ? cy + c2 : c2;
            const double x = rel ? cx + c3 : c3, y = rel ? cy + c4 : c4;
            path.AddCurveToPoint(map_pt(x1, y1), map_pt(x2, y2), map_pt(x, y));
            lc2x = x2, lc2y = y2, cx = x, cy = y;
            last = 'C';
        } else if (c == 'S' && number(a) && number(b) && number(c1) && number(c2)) {
            const double x1 = (last == 'C' || last == 'S') ? 2 * cx - lc2x : cx;
            const double y1 = (last == 'C' || last == 'S') ? 2 * cy - lc2y : cy;
            const double x2 = rel ? cx + a : a, y2 = rel ? cy + b : b, x = rel ? cx + c1 : c1, y = rel ? cy + c2 : c2;
            path.AddCurveToPoint(map_pt(x1, y1), map_pt(x2, y2), map_pt(x, y));
            lc2x = x2, lc2y = y2, cx = x, cy = y;
            last = 'S';
        } else
            break; // unknown command or a malformed number: draw what was read
    }
    return path;
}

wxColour col(unsigned r, unsigned g, unsigned b) { return wxColour(r, g, b); }

} // namespace

// ---- Small painted controls in the Slyce look ----

// A vertical list of tabs, each with the number of changed values in it.
class TabList : public wxPanel
{
public:
    TabList(wxWindow* parent, std::function<void(size_t)> on_pick) : wxPanel(parent), m_on_pick(std::move(on_pick))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &TabList::on_paint, this);
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
            const int i = e.GetY() / row_h();
            if (i >= 0 && size_t(i) < m_labels.size() && m_on_pick)
                m_on_pick(size_t(i));
        });
        Bind(wxEVT_MOTION, [this](wxMouseEvent& e) { set_hover(e.GetY() / row_h()); e.Skip(); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { set_hover(-1); e.Skip(); });
    }
    void set(std::vector<wxString> labels, std::vector<int> counts, size_t selected)
    {
        m_labels = std::move(labels), m_counts = std::move(counts), m_selected = selected;
        SetMinSize(wxSize(FromDIP(176), int(m_labels.size()) * row_h()));
        Refresh();
    }

private:
    int  row_h() const { return FromDIP(38); }
    void set_hover(int i) { if (i != m_hover) { m_hover = i; Refresh(); } }
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        wxGCDC gdc(dc);
        dc.SetBackground(wxBrush(Theme::surface()));
        dc.Clear();
        gdc.SetFont(Label::Body_14);
        const int w = GetClientSize().x, h = row_h(), pad = FromDIP(10);
        for (size_t i = 0; i < m_labels.size(); ++i) {
            const int  y   = int(i) * h;
            const bool sel = i == m_selected;
            if (sel || int(i) == m_hover) {
                gdc.SetPen(*wxTRANSPARENT_PEN);
                gdc.SetBrush(wxBrush(sel ? col(42, 42, 44) : Theme::hover()));
                gdc.DrawRoundedRectangle(FromDIP(4), y + FromDIP(2), w - FromDIP(8), h - FromDIP(4), FromDIP(9));
            }
            gdc.SetTextForeground(sel ? Theme::text() : Theme::text_soft());
            const wxSize ts = gdc.GetTextExtent(m_labels[i]);
            gdc.DrawText(m_labels[i], pad + FromDIP(4), y + (h - ts.y) / 2);
            if (i < m_counts.size() && m_counts[i] > 0) {
                const wxString n  = wxString::Format("%d", m_counts[i]);
                gdc.SetFont(Label::Body_12);
                const wxSize   ns = gdc.GetTextExtent(n);
                gdc.SetTextForeground(col(110, 110, 115));
                gdc.DrawText(n, w - pad - ns.x - FromDIP(4), y + (h - ns.y) / 2);
                gdc.SetFont(Label::Body_14);
            }
        }
    }

    std::function<void(size_t)> m_on_pick;
    std::vector<wxString>       m_labels;
    std::vector<int>            m_counts;
    size_t                      m_selected { 0 };
    int                         m_hover { -1 };
};

// A row of rounded chips, one selected (white). A chip may have a second, softer line.
class ChipRow : public wxPanel
{
public:
    struct Chip { wxString title; wxString sub; };
    ChipRow(wxWindow* parent, std::vector<Chip> chips, std::function<void(int)> on_pick)
        : wxPanel(parent), m_chips(std::move(chips)), m_on_pick(std::move(on_pick))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &ChipRow::on_paint, this);
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
            const int i = hit(e.GetPosition());
            if (i >= 0 && m_on_pick)
                m_on_pick(i);
        });
        Bind(wxEVT_MOTION, [this](wxMouseEvent& e) { const int i = hit(e.GetPosition()); if (i != m_hover) { m_hover = i; Refresh(); } e.Skip(); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { m_hover = -1; Refresh(); e.Skip(); });
        update_size();
    }
    void set_selected(int i) { if (i != m_selected) { m_selected = i; Refresh(); } }
    void set_background(const wxColour& c) { m_bg = c; Refresh(); }
    void update_size()
    {
        wxClientDC dc(this);
        int x = 0;
        m_x.clear();
        for (const Chip& c : m_chips) {
            dc.SetFont(Label::Body_13);
            int tw = dc.GetTextExtent(c.title).x;
            if (!c.sub.empty()) {
                dc.SetFont(Label::Body_11);
                tw = std::max(tw, dc.GetTextExtent(c.sub).x);
            }
            const int w = tw + FromDIP(20);
            m_x.push_back({ x, w });
            x += w + FromDIP(4);
        }
        const bool two = std::any_of(m_chips.begin(), m_chips.end(), [](const Chip& c) { return !c.sub.empty(); });
        SetMinSize(wxSize(x, FromDIP(two ? 46 : 30)));
    }

private:
    int hit(const wxPoint& p) const
    {
        for (size_t i = 0; i < m_x.size(); ++i)
            if (p.x >= m_x[i].first && p.x < m_x[i].first + m_x[i].second)
                return int(i);
        return -1;
    }
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        wxGCDC gdc(dc);
        dc.SetBackground(wxBrush(m_bg));
        dc.Clear();
        const int h = GetClientSize().y;
        for (size_t i = 0; i < m_chips.size() && i < m_x.size(); ++i) {
            const bool sel = int(i) == m_selected;
            gdc.SetPen(*wxTRANSPARENT_PEN);
            if (sel || int(i) == m_hover) {
                gdc.SetBrush(wxBrush(sel ? Theme::text() : Theme::hover()));
                gdc.DrawRoundedRectangle(m_x[i].first, 0, m_x[i].second, h, FromDIP(7));
            }
            const Chip& c = m_chips[i];
            gdc.SetFont(Label::Body_13);
            gdc.SetTextForeground(sel ? Theme::bg() : Theme::text_soft());
            const wxSize ts = gdc.GetTextExtent(c.title);
            if (c.sub.empty()) {
                gdc.DrawText(c.title, m_x[i].first + (m_x[i].second - ts.x) / 2, (h - ts.y) / 2);
                continue;
            }
            gdc.SetFont(Label::Body_11);
            const wxSize ss = gdc.GetTextExtent(c.sub);
            const int    y0 = (h - ts.y - ss.y) / 2;
            gdc.SetFont(Label::Body_13);
            gdc.DrawText(c.title, m_x[i].first + (m_x[i].second - ts.x) / 2, y0);
            gdc.SetFont(Label::Body_11);
            gdc.SetTextForeground(sel ? col(60, 60, 64) : col(110, 110, 115));
            gdc.DrawText(c.sub, m_x[i].first + (m_x[i].second - ss.x) / 2, y0 + ts.y);
        }
    }

    std::vector<Chip>                m_chips;
    std::function<void(int)>         m_on_pick;
    std::vector<std::pair<int, int>> m_x; // left and width of each chip
    int                              m_selected { -1 };
    int                              m_hover { -1 };
    wxColour                         m_bg { Theme::bg() };
};

// The sparse infill patterns as tiles with an icon; the default (honeycomb) carries a badge.
class InfillTiles : public wxPanel
{
public:
    struct Tile { std::string key; wxString label; wxString note; std::string path; };
    InfillTiles(wxWindow* parent, std::vector<Tile> tiles, std::string selected,
                std::function<void(const std::string&)> on_pick, std::function<void(const wxString&)> on_hover)
        : wxPanel(parent), m_tiles(std::move(tiles)), m_selected(std::move(selected)), m_on_pick(std::move(on_pick)), m_on_hover(std::move(on_hover))
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &InfillTiles::on_paint, this);
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
            const int i = hit(e.GetPosition());
            if (i >= 0 && m_on_pick)
                m_on_pick(m_tiles[i].key);
        });
        Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
            const int i = hit(e.GetPosition());
            if (i != m_hover) {
                m_hover = i;
                Refresh();
                if (m_on_hover)
                    m_on_hover(i >= 0 ? m_tiles[i].label + ": " + m_tiles[i].note : wxString());
            }
            e.Skip();
        });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) {
            m_hover = -1;
            Refresh();
            if (m_on_hover)
                m_on_hover(wxString());
            e.Skip();
        });
        const int rows = (int(m_tiles.size()) + COLS - 1) / COLS;
        SetMinSize(wxSize(COLS * tile_w() + (COLS - 1) * gap(), rows * tile_h() + (rows - 1) * gap()));
    }

private:
    static constexpr int COLS = 6;
    int tile_w() const { return FromDIP(108); }
    int tile_h() const { return FromDIP(84); }
    int gap() const { return FromDIP(6); }
    int hit(const wxPoint& p) const
    {
        const int c = p.x / (tile_w() + gap()), r = p.y / (tile_h() + gap());
        const int i = r * COLS + c;
        return c < COLS && i >= 0 && i < int(m_tiles.size()) ? i : -1;
    }
    void on_paint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(Theme::surface()));
        dc.Clear();
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (!gc)
            return;
        for (size_t i = 0; i < m_tiles.size(); ++i) {
            const Tile& t   = m_tiles[i];
            const bool  sel = t.key == m_selected;
            const double x = double((int(i) % COLS) * (tile_w() + gap())), y = double((int(i) / COLS) * (tile_h() + gap()));
            gc->SetPen(wxPen(sel ? Theme::text() : (int(i) == m_hover ? col(74, 74, 78) : Theme::selected()), 1));
            gc->SetBrush(wxBrush(sel ? Theme::text() : Theme::surface()));
            gc->DrawRoundedRectangle(x + 0.5, y + 0.5, tile_w() - 1, tile_h() - 1, FromDIP(10));
            const wxColour ink = sel ? Theme::bg() : Theme::text_soft();
            // Icon: the 44 x 26 viewBox scaled to the tile, as in the mockup.
            const double s  = FromDIP(100) / 100.0;
            const double iw = 44 * s, ih = 26 * s;
            gc->SetPen(wxPen(ink, std::max(1, FromDIP(1))));
            gc->SetBrush(*wxTRANSPARENT_BRUSH);
            gc->StrokePath(parse_path(*gc, t.path, s, s, x + (tile_w() - iw) / 2, y + FromDIP(10)));
            gc->SetFont(Label::Body_11, ink);
            double tw, th;
            gc->GetTextExtent(t.label, &tw, &th);
            gc->DrawText(t.label, x + std::max(4.0, (tile_w() - tw) / 2), y + FromDIP(10) + ih + FromDIP(6));
            if (t.key == "honeycomb") {
                // TRN Badge on the infill tile that is Slyce's suggested default.
                const wxString badge = _L("DEFAULT");
                gc->SetFont(Label::Body_9, sel ? col(60, 60, 64) : col(110, 110, 115));
                double bw, bh;
                gc->GetTextExtent(badge, &bw, &bh);
                gc->DrawText(badge, x + (tile_w() - bw) / 2, y + FromDIP(10) + ih + FromDIP(6) + th);
            }
        }
    }

    std::vector<Tile>                       m_tiles;
    std::string                             m_selected;
    std::function<void(const std::string&)> m_on_pick;
    std::function<void(const wxString&)>    m_on_hover;
    int                                     m_hover { -1 };
};

// ---- The window ----

static SettingsWindow* s_window = nullptr;

void SettingsWindow::open(const std::string& tab)
{
    if (s_window == nullptr)
        s_window = new SettingsWindow(wxGetApp().mainframe);
    if (!tab.empty())
        for (size_t i = 0; i < tab_defs().size(); ++i)
            if (tab == tab_defs()[i].id)
                s_window->m_tab = i;
    s_window->m_search.clear();
    if (s_window->m_search_ctrl)
        s_window->m_search_ctrl->GetTextCtrl()->ChangeValue(wxEmptyString);
    s_window->refresh();
    s_window->Show();
    s_window->Raise();
}

SettingsWindow::SettingsWindow(wxWindow* parent)
    : DPIDialog(parent, wxID_ANY, _L("Settings"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    SetBackgroundColour(Theme::bg());
    SetFont(Theme::ui_font(Label::Body_13));
    if (const AppConfig* cfg = wxGetApp().app_config) {
        const std::string mode = cfg->get(MODE_KEY);
        m_mode = mode == "simple" ? Mode::Simple : mode == "expert" ? Mode::Expert : Mode::Advanced;
    }

    auto* top = new wxBoxSizer(wxVERTICAL);

    // Header: search, scope, mode.
    auto* header = new wxBoxSizer(wxHORIZONTAL);
    m_search_ctrl = new ::TextInput(this, wxEmptyString, wxEmptyString, "search", wxDefaultPosition, wxSize(FromDIP(320), -1));
    m_search_ctrl->GetTextCtrl()->SetHint(_L("Search settings, e.g. seam, brim, ironing"));
    m_search_ctrl->GetTextCtrl()->Bind(wxEVT_TEXT, [this](wxCommandEvent& e) {
        m_search = m_search_ctrl->GetTextCtrl()->GetValue();
        schedule_refresh();
        e.Skip();
    });
    header->Add(m_search_ctrl, 0, wxALIGN_CENTER_VERTICAL);
    header->AddStretchSpacer();

    m_scope_ctrl = new ::ComboBox(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(200), -1), 0, nullptr, wxCB_READONLY);
    m_scope_ctrl->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent& e) {
        m_scope = e.GetSelection() - 1;
        schedule_refresh();
    });
    header->Add(m_scope_ctrl, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));

    m_modes = new ChipRow(this, { { _L("Simple"), {} }, { _L("Advanced"), {} }, { _L("Expert"), {} } }, [this](int i) {
        m_mode = Mode(i);
        if (AppConfig* cfg = wxGetApp().app_config)
            cfg->set(MODE_KEY, i == 0 ? "simple" : i == 2 ? "expert" : "advanced");
        schedule_refresh();
    });
    header->Add(m_modes, 0, wxALIGN_CENTER_VERTICAL);
    top->Add(header, 0, wxEXPAND | wxALL, FromDIP(16));

    // Body: the tab list and the scrolled content.
    auto* body = new wxBoxSizer(wxHORIZONTAL);
    m_tabs = new TabList(this, [this](size_t i) { select_tab(i); });
    body->Add(m_tabs, 0, wxEXPAND | wxLEFT | wxBOTTOM, FromDIP(12));
    m_content = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    m_content->SetScrollRate(0, FromDIP(12));
    m_content->SetBackgroundColour(Theme::bg());
    body->Add(m_content, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    top->Add(body, 1, wxEXPAND);

    SetSizerAndFit(top);
    SetSize(FromDIP(wxSize(1060, 760)));
    SetMinSize(FromDIP(wxSize(820, 520)));
    CenterOnParent();

    m_refresh_timer.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        if (wxTheApp->GetMainLoop() != wxEventLoopBase::GetActive()) {
            m_refresh_timer.StartOnce(100); // a modal dialog is open: try again after it closes
            return;
        }
        m_refresh_pending = false;
        refresh();
    });

    // Values may change elsewhere (Process tab, preset switch, objects): re-read when the window is activated.
    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& e) {
        if (e.GetActive())
            schedule_refresh();
        e.Skip();
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { Hide(); });
}

SettingsWindow::~SettingsWindow()
{
    m_refresh_timer.Stop();
    if (s_window == this)
        s_window = nullptr;
}

void SettingsWindow::on_dpi_changed(const wxRect&)
{
    m_modes->update_size();
    refresh();
    GetSizer()->SetSizeHints(this);
    Refresh();
}

void SettingsWindow::select_tab(size_t idx)
{
    m_tab = std::min(idx, tab_defs().size() - 1);
    if (!m_search.empty()) {
        m_search.clear();
        m_search_ctrl->GetTextCtrl()->ChangeValue(wxEmptyString);
    }
    schedule_refresh();
}

void SettingsWindow::schedule_refresh()
{
    if (m_refresh_pending)
        return;
    m_refresh_pending = true;
    // A refresh rebuilds every field, so it must not run inside a field's own handler. CallAfter is not enough:
    // a field that rejects a value shows a modal message from its handler, and CallAfter work runs inside that
    // dialog's nested event loop, destroying the field under its own feet. The timer waits for the main loop.
    m_refresh_timer.StartOnce(30);
}

void SettingsWindow::load_config()
{
    m_config.clear();
    Tab* tab = wxGetApp().get_tab(Preset::TYPE_PRINT);
    if (tab != nullptr && tab->get_config() != nullptr)
        m_config = *tab->get_config();
    const Model& model = wxGetApp().plater()->model();
    if (m_scope >= int(model.objects.size()))
        m_scope = -1;
    if (m_scope >= 0)
        m_config.apply(model.objects[m_scope]->config.get());
}

void SettingsWindow::refresh()
{
    if (wxGetApp().plater() == nullptr)
        return;
    load_config();

    // Scope list: Global and every object.
    const Model& model = wxGetApp().plater()->model();
    wxArrayString scopes;
    scopes.push_back(_L("Global"));
    for (const ModelObject* o : model.objects)
        scopes.push_back(from_u8(o->name));
    m_scope_ctrl->Set(scopes);
    m_scope_ctrl->SetSelection(m_scope + 1);
    m_modes->set_selected(int(m_mode));

    update_tab_counts();
    build_content();
}

bool SettingsWindow::key_available(const std::string& key) const
{
    if (!m_config.has(key) || print_config_def.get(key) == nullptr)
        return false;
    if (m_scope < 0)
        return true;
    // Per object: only settings an object can override.
    static const PrintObjectConfig object_defaults;
    static const PrintRegionConfig region_defaults;
    return object_defaults.has(key) || region_defaults.has(key);
}

bool SettingsWindow::key_in_mode(const std::string& key) const
{
    const ConfigOptionDef* def = print_config_def.get(key);
    const ConfigOptionMode limit = m_mode == Mode::Simple ? comSimple : m_mode == Mode::Advanced ? comAdvanced : comExpert;
    return def != nullptr && def->mode <= limit;
}

bool SettingsWindow::is_changed(const std::string& key) const
{
    if (m_scope >= 0) {
        const Model& model = wxGetApp().plater()->model();
        return model.objects[m_scope]->config.has(key);
    }
    const PresetBundle* bundle = wxGetApp().preset_bundle;
    const Preset*       parent = bundle ? bundle->prints.get_selected_preset_parent() : nullptr;
    const ConfigOption* now    = m_config.option(key);
    const ConfigOption* base   = parent ? parent->config.option(key) : nullptr;
    return now != nullptr && base != nullptr && *now != *base;
}

std::string SettingsWindow::first_filament() const
{
    const PresetBundle* bundle = wxGetApp().preset_bundle;
    return bundle && !bundle->filament_presets.empty() ? bundle->filament_presets.front() : std::string();
}

void SettingsWindow::update_tab_counts()
{
    std::vector<wxString> labels;
    std::vector<int>      counts;
    for (size_t t = 0; t < tab_defs().size(); ++t) {
        labels.push_back(_(tab_defs()[t].label));
        int n = 0;
        auto count = [&](const std::string& key) { if (key_available(key) && is_changed(key)) ++n; };
        for (const GroupDef& g : tab_defs()[t].groups)
            std::for_each(g.keys.begin(), g.keys.end(), count);
        std::for_each(remaining_keys()[t].begin(), remaining_keys()[t].end(), count);
        if (t == 1)
            count("sparse_infill_pattern");
        counts.push_back(n);
    }
    m_tabs->set(std::move(labels), std::move(counts), m_search.empty() ? m_tab : size_t(-1));
}

void SettingsWindow::build_content()
{
    wxWindowUpdateLocker lock(m_content);
    const int scroll_y = m_content->GetScrollPos(wxVERTICAL);
    m_groups.clear();
    m_content->DestroyChildren();
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    if (!m_search.empty())
        build_search_results(sizer);
    else {
        const TabDef& tab = tab_defs()[m_tab];
        if (std::string(tab.id) == "Quality")
            build_quality_presets(sizer);
        if (std::string(tab.id) == "Strength")
            build_infill_tiles(sizer);
        for (const GroupDef& g : tab.groups)
            add_group(sizer, _(g.title), g.keys);
        if (m_mode == Mode::Expert)
            add_group(sizer, _L("More settings"), remaining_keys()[m_tab]);
    }

    m_content->SetSizer(sizer);
    paint_slyce(m_content);
    m_content->FitInside();
    m_content->Layout();
    if (m_search.empty())
        m_content->Scroll(0, scroll_y);
}

void SettingsWindow::build_search_results(wxSizer* sizer)
{
    const wxString query = m_search.Lower();
    int found = 0;
    for (size_t t = 0; t < tab_defs().size() && found < 80; ++t) {
        std::vector<std::string> keys;
        auto consider = [&](const std::string& key) {
            const ConfigOptionDef* def = print_config_def.get(key);
            if (def == nullptr || !key_available(key))
                return;
            if (_(def->label).Lower().Contains(query) || from_u8(key).Contains(query) || _(def->tooltip).Lower().Contains(query))
                keys.push_back(key);
        };
        for (const GroupDef& g : tab_defs()[t].groups)
            std::for_each(g.keys.begin(), g.keys.end(), consider);
        std::for_each(remaining_keys()[t].begin(), remaining_keys()[t].end(), consider);
        if (t == 1)
            consider("sparse_infill_pattern");
        if (keys.empty())
            continue;
        found += int(keys.size());
        const Mode mode = m_mode;
        m_mode          = Mode::Expert; // search finds every setting, whatever the mode
        add_group(sizer, _(tab_defs()[t].label), keys);
        m_mode = mode;
    }
    if (found == 0) {
        // TRN Shown in the settings window when the search matches nothing.
        auto* none = new wxStaticText(m_content, wxID_ANY, _L("No setting matches this search."));
        sizer->Add(none, 0, wxALL, FromDIP(12));
    }
}

void SettingsWindow::build_quality_presets(wxSizer* sizer)
{
    struct Q { double h; const char* name; };
    static const Q presets[] = { { 0.08, L("Extra fine") }, { 0.12, L("Fine") }, { 0.16, L("Optimal") },
                                 { 0.20, L("Standard") }, { 0.24, L("Draft") }, { 0.28, L("Extra draft") } };
    std::vector<ChipRow::Chip> chips;
    int selected = -1;
    const double lh = m_config.has("layer_height") ? m_config.opt_float("layer_height") : 0.;
    for (size_t i = 0; i < std::size(presets); ++i) {
        // TRN Layer height on a quality preset chip, in millimetres.
        chips.push_back({ format_wxstr(_L("%1% mm"), wxString::Format("%.2f", presets[i].h)), _(presets[i].name) });
        if (std::abs(lh - presets[i].h) < 1e-6)
            selected = int(i);
    }
    auto* title = new wxStaticText(m_content, wxID_ANY, _L("Quality preset"));
    title->SetFont(Label::Head_13);
    sizer->Add(title, 0, wxLEFT | wxTOP, FromDIP(8));
    auto* row = new ChipRow(m_content, std::move(chips), [this](int i) {
        const double new_h = presets[i].h;
        const double old_h = m_config.opt_float("layer_height");
        if (old_h <= 0. || std::abs(new_h - old_h) < 1e-9)
            return;
        // Only the layer height changes; the shells keep their thickness in mm, so the part stays as strong.
        DynamicPrintConfig v;
        v.set_key_value("layer_height", new ConfigOptionFloat(new_h));
        for (const char* key : { "top_shell_layers", "bottom_shell_layers" })
            if (m_config.has(key)) {
                const int layers = m_config.opt_int(key);
                v.set_key_value(key, new ConfigOptionInt(layers == 0 ? 0 : std::max(1, int(std::ceil(layers * old_h / new_h - 1e-6)))));
            }
        apply_values(std::move(v));
    });
    row->set_background(Theme::bg());
    row->set_selected(selected);
    sizer->Add(row, 0, wxALL, FromDIP(8));
    // TRN Note under the quality presets in the settings window.
    auto* note = new wxStaticText(m_content, wxID_ANY, _L("Changes the layer height only. Top and bottom shells keep their thickness."));
    sizer->Add(note, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
}

void SettingsWindow::build_infill_tiles(wxSizer* sizer)
{
    const ConfigOptionDef* def = print_config_def.get("sparse_infill_pattern");
    if (def == nullptr || !key_available("sparse_infill_pattern"))
        return;
    const std::string current = m_config.option("sparse_infill_pattern")->serialize();

    // The engine's patterns, honeycomb first, then the mockup's order, then any the mockup does not know.
    std::vector<InfillTiles::Tile> tiles;
    const auto& info = pattern_info();
    std::vector<std::string> order { "honeycomb", "grid", "gyroid", "cubic", "adaptivecubic", "quartercubic", "supportcubic",
                                     "lightning", "triangles", "tri-hexagon", "3dhoneycomb", "lateral-honeycomb", "lateral-lattice",
                                     "crosshatch", "tpmsd", "tpmsfk", "rectilinear", "alignedrectilinear", "line", "zigzag",
                                     "crosszag", "lockedzag", "concentric", "spiralinset", "hilbertcurve", "archimedeanchords",
                                     "octagramspiral" };
    const std::vector<std::string>& values = def->enum_values;
    for (const std::string& v : values)
        if (std::find(order.begin(), order.end(), v) == order.end())
            order.push_back(v);
    for (const std::string& key : order) {
        const auto it = std::find(values.begin(), values.end(), key);
        if (it == values.end())
            continue;
        const size_t idx   = size_t(it - values.begin());
        const auto&  label = def->enum_labels;
        const auto   pi    = info.find(key);
        tiles.push_back({ key, idx < label.size() ? _(label[idx]) : from_u8(key), pi != info.end() ? _(pi->second.note) : wxString(),
                          pi != info.end() ? std::string(pi->second.path) : std::string("M0 13h44") });
    }

    auto* head = new wxBoxSizer(wxHORIZONTAL);
    // TRN Title above the infill pattern tiles; %1% is the number of patterns.
    auto* title = new wxStaticText(m_content, wxID_ANY, format_wxstr(_L("Infill pattern · %1% patterns"), tiles.size()));
    title->SetFont(Label::Head_13);
    head->Add(title, 0, wxALIGN_CENTER_VERTICAL);
    head->AddStretchSpacer();

    const std::string filament = first_filament();
    const bool        remember = !filament.empty() && !remembered_infill(filament).empty();
    if (!filament.empty() && m_scope < 0) {
        auto* check = new ::CheckBox(m_content);
        check->SetValue(remember);
        check->Bind(wxEVT_TOGGLEBUTTON, [this, check, filament](wxCommandEvent& e) {
            if (check->GetValue())
                remember_infill(filament, m_config.option("sparse_infill_pattern")->serialize());
            else
                forget_infill(filament);
            e.Skip();
        });
        // TRN Switch beside the infill tiles; %1% is the filament preset name.
        auto* label = new wxStaticText(m_content, wxID_ANY, format_wxstr(_L("Remember for %1%"), from_u8(filament)));
        head->Add(label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
        head->Add(check, 0, wxALIGN_CENTER_VERTICAL);
    }
    sizer->Add(head, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));

    wxString current_note;
    for (const auto& t : tiles)
        if (t.key == current)
            current_note = t.label + ": " + t.note;
    auto* note  = new wxStaticText(m_content, wxID_ANY, current_note);
    auto* grid  = new InfillTiles(m_content, std::move(tiles), current,
        [this, filament](const std::string& key) {
            DynamicPrintConfig v;
            ConfigOption* opt = print_config_def.get("sparse_infill_pattern")->create_default_option();
            if (!opt->deserialize(key)) {
                delete opt;
                return;
            }
            v.set_key_value("sparse_infill_pattern", opt);
            if (m_scope < 0 && !filament.empty() && !remembered_infill(filament).empty())
                remember_infill(filament, key);
            apply_values(std::move(v));
        },
        [note, current_note](const wxString& hovered) { note->SetLabel(hovered.empty() ? current_note : hovered); });
    sizer->Add(grid, 0, wxALL, FromDIP(8));
    sizer->Add(note, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
}

void SettingsWindow::add_group(wxSizer* sizer, const wxString& title, const std::vector<std::string>& keys)
{
    std::vector<std::string> shown;
    for (const std::string& key : keys)
        if (key_available(key) && key_in_mode(key))
            shown.push_back(key);
    if (shown.empty())
        return;

    auto og = std::make_shared<ConfigOptionsGroup>(m_content, title, &m_config, false);
    og->label_width = 22;
    og->m_on_change = [this](const t_config_option_key& key, const boost::any&) { on_value_changed(key); };
    for (const std::string& key : shown) {
        Option option = og->get_option(key);
        if (is_changed(key)) {
            // A dot marks a value that differs from the system preset (Global) or is set for the object.
            const wxString label = _(option.opt.label.empty() ? option.opt.full_label : option.opt.label);
            option.opt.label     = into_u8(wxString::FromUTF8("● ") + label);
        }
        og->append_single_option_line(option);
    }
    og->activate();
    og->reload_config();
    // Orca's group box takes the Slyce graphite instead of its palette colour.
    if (auto* box = dynamic_cast<LabeledStaticBox*>(og->stb))
        box->SetBoxColors(StateColor(Theme::surface()), StateColor(Theme::text()));
    sizer->Add(og->sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));
    m_groups.push_back(og);
}

void SettingsWindow::paint_slyce(wxWindow* root)
{
    // Orca's input widgets keep their own colours; panels, group boxes and labels take the Slyce palette.
    for (wxWindow* w : root->GetChildren()) {
        const wxString cls = w->GetClassInfo()->GetClassName();
        if (cls == "wxStaticText") {
            const bool heading = w->GetFont().GetWeight() >= wxFONTWEIGHT_SEMIBOLD;
            w->SetForegroundColour(heading ? Theme::text() : Theme::text_soft());
            w->SetBackgroundColour(w->GetParent() && dynamic_cast<LabeledStaticBox*>(w->GetParent()) ? Theme::surface() : Theme::bg());
        } else if (cls == "wxStaticBox") {
            w->SetForegroundColour(Theme::text());
            w->SetBackgroundColour(Theme::bg());
        } else if (cls == "wxPanel" || cls == "wxWindow")
            w->SetBackgroundColour(Theme::bg());
        if (cls == "wxPanel" || cls == "wxWindow" || cls == "wxStaticBox" || dynamic_cast<LabeledStaticBox*>(w))
            paint_slyce(w);
    }
}

void SettingsWindow::apply_values(DynamicPrintConfig values)
{
    if (m_scope < 0)
        set_process_values(std::move(values));
    else {
        Model& model = wxGetApp().plater()->model();
        if (m_scope >= int(model.objects.size()))
            return;
        wxGetApp().plater()->take_snapshot("Change object settings");
        for (const std::string& key : values.keys())
            model.objects[m_scope]->config.set_key_value(key, values.option(key)->clone());
        wxGetApp().obj_list()->changed_object(m_scope);
    }
    schedule_refresh();
}

void SettingsWindow::on_value_changed(const std::string& key)
{
    const ConfigOption* opt = m_config.option(key);
    if (opt == nullptr)
        return;
    DynamicPrintConfig v;
    v.set_key_value(key, opt->clone());
    apply_values(std::move(v));
}

} } } // namespace Slic3r::GUI::Slyce
