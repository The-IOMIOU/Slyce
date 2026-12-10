// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "FloatingMenu.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <wx/string.h>
#include <wx/utils.h>

#include "libslic3r/AppConfig.hpp"
#include "libslic3r/Config.hpp"
#include "libslic3r/LocalesUtils.hpp"
#include "libslic3r/Preset.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/format.hpp"
#include "slic3r/GUI/GLCanvas3D.hpp"
#include "slic3r/GUI/GUI.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/ImGuiWrapper.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "ProcessConfig.hpp"
#include "SettingsWindow.hpp"
#include "WorkspaceWindow.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {

// Palette of the approved mockups (docs/ui/mockups/Main.dc.html). Neutral graphite, no tint, no accent;
// colour only for meaning (filaments, red errors, blue notices). The wx side uses the same values (Theme.hpp).
const ImU32 COL_PANEL        = IM_COL32(20, 20, 21, 240);   // rgba(20,20,21,.94)
const ImU32 COL_PANEL_BORDER = IM_COL32(255, 255, 255, 20); // rgba(255,255,255,.08)
const ImU32 COL_SECTION      = IM_COL32(25, 25, 26, 255);   // #19191A
const ImU32 COL_TEXT         = IM_COL32(242, 242, 242, 255);// #F2F2F2
const ImU32 COL_TEXT_SOFT    = IM_COL32(161, 161, 166, 255);// #A1A1A6
const ImU32 COL_TEXT_MUTED   = IM_COL32(110, 110, 115, 255);// #6E6E73
const ImU32 COL_DASH         = IM_COL32(74, 74, 78, 255);   // #4A4A4E
const ImU32 COL_OUTLINE      = IM_COL32(44, 44, 46, 255);   // #2C2C2E
const ImU32 COL_HOVER        = IM_COL32(35, 35, 37, 255);   // #232325
const ImU32 COL_SELECTED     = IM_COL32(44, 44, 46, 255);   // #2C2C2E

ImVec4 to_vec4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// Timings and sizes from the mockup, in seconds and DIP.
constexpr double HOLD_TIME   = 0.65;
constexpr double CUT_TIME    = 0.42; // shake length; the second panel appears after it
constexpr double BLADE_TIME  = 0.38;
constexpr double SLIDE_TIME  = 0.35; // the second panel coming out from behind the first
constexpr double SNAP_TIME   = 0.25; // a dropped panel gliding to its dock
constexpr float  MARGIN      = 16.f;
constexpr float  GAP         = 12.f; // between two panels side by side
constexpr float  PANEL_WIDTH = 340.f;
constexpr float  ROUNDING    = 20.f;
constexpr float  SNAP_ZONE   = 56.f; // a panel dropped this close to the left or right edge docks there
constexpr float  TOOLBAR_CLEARANCE = 72.f; // a free panel's default top, clear of the in-canvas toolbar

// Wall-clock seconds. ImGui::GetTime() is not used: Orca caps ImGui's DeltaTime at 1/60 s per frame
// (ImGuiWrapper::new_frame), so on a canvas drawing fewer than 60 frames a second ImGui's clock runs slow
// and every timing here would stretch with the frame rate.
double now_seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

float ease_out_cubic(float t) { t = std::clamp(t, 0.f, 1.f); return 1.f - std::pow(1.f - t, 3.f); }

// The mockup's CSS keyframes: shake{0%,100% 0,0 | 15% -7,3 | 30% 6,-4 | 45% -4,2 | 60% 3,-2 | 80% -1,1}.
void shake_at(float t, float& x, float& y)
{
    static const float keys[][3] = { {0.f, 0.f, 0.f}, {.15f, -7.f, 3.f}, {.30f, 6.f, -4.f}, {.45f, -4.f, 2.f},
                                     {.60f, 3.f, -2.f}, {.80f, -1.f, 1.f}, {1.f, 0.f, 0.f} };
    x = y = 0.f;
    if (t <= 0.f || t >= 1.f)
        return;
    for (size_t i = 1; i < std::size(keys); ++i) {
        if (t <= keys[i][0]) {
            const float f = (t - keys[i - 1][0]) / (keys[i][0] - keys[i - 1][0]);
            x = keys[i - 1][1] + (keys[i][1] - keys[i - 1][1]) * f;
            y = keys[i - 1][2] + (keys[i][2] - keys[i - 1][2]) * f;
            return;
        }
    }
}

// A rounded section card spanning the window's content width; content is drawn by `body`.
template<class F> void section(float scale, F&& body)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float  pad   = 14.f * scale;
    const float  width = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorScreenPos(ImVec2(start.x + pad, start.y + pad));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(width - 2.f * pad);
    body(width - 2.f * pad);
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    const float end_y = ImGui::GetItemRectMax().y + pad;
    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(start, ImVec2(start.x + width, end_y), COL_SECTION, 14.f * scale);
    dl->ChannelsMerge();
    ImGui::SetCursorScreenPos(ImVec2(start.x, end_y + 10.f * scale));
    ImGui::Dummy(ImVec2(0.f, 0.f));
}

std::vector<std::string> filament_names()
{
    std::vector<std::string> out;
    if (const PresetBundle* bundle = wxGetApp().preset_bundle)
        out = bundle->filament_presets;
    return out;
}

ImU32 filament_colour(size_t idx)
{
    const PresetBundle* bundle = wxGetApp().preset_bundle;
    if (bundle == nullptr)
        return COL_TEXT_SOFT;
    const auto* colours = bundle->project_config.option<ConfigOptionStrings>("filament_colour");
    if (colours == nullptr || idx >= colours->values.size())
        return COL_TEXT_SOFT;
    const std::string& c = colours->values[idx];
    unsigned r = 0, g = 0, b = 0;
    if (c.size() >= 7 && c[0] == '#' && std::sscanf(c.c_str() + 1, "%02x%02x%02x", &r, &g, &b) == 3)
        return IM_COL32(r, g, b, 255);
    return COL_TEXT_SOFT;
}

// A flat button: transparent, or filled when `selected`. Returns true when clicked.
bool flat_button(const std::string& label, bool selected, float scale)
{
    ImGui::PushStyleColor(ImGuiCol_Button, selected ? to_vec4(COL_SELECTED) : ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, to_vec4(selected ? COL_SELECTED : COL_HOVER));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, to_vec4(COL_SELECTED));
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(selected ? COL_TEXT : COL_TEXT_SOFT));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f * scale, 5.f * scale));
    const bool clicked = ImGui::Button(label.c_str());
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    return clicked;
}

// Runs `f` on the main thread after the current frame: window work never runs inside a render pass.
template<class F> void after_frame(F&& f) { wxGetApp().CallAfter(std::forward<F>(f)); }

void select_tab(const wxString& id)
{
    after_frame([id] {
        if (MainFrame* frame = wxGetApp().mainframe)
            frame->request_select_tab(id);
    });
}

enum class PrintStyle { Standard, FuzzySkin, Vase, NonPlanar, IronedTop };

PrintStyle current_style(const DynamicPrintConfig& c)
{
    if (c.opt_bool("spiral_mode"))
        return PrintStyle::Vase;
    if (c.opt_enum<FuzzySkinType>("fuzzy_skin") != FuzzySkinType::None)
        return PrintStyle::FuzzySkin;
    if (c.opt_enum<IroningType>("ironing_type") != IroningType::NoIroning)
        return PrintStyle::IronedTop;
    return PrintStyle::Standard;
}

DynamicPrintConfig style_values(PrintStyle s)
{
    DynamicPrintConfig v;
    v.set_key_value("spiral_mode", new ConfigOptionBool(s == PrintStyle::Vase));
    v.set_key_value("fuzzy_skin", new ConfigOptionEnum<FuzzySkinType>(s == PrintStyle::FuzzySkin ? FuzzySkinType::External : FuzzySkinType::None));
    v.set_key_value("ironing_type", new ConfigOptionEnum<IroningType>(s == PrintStyle::IronedTop ? IroningType::TopSurfaces : IroningType::NoIroning));
    return v;
}

// ImGui::PushTextWrapPos() takes a window-local x; this takes a screen x.
void push_wrap_at(float screen_x) { ImGui::PushTextWrapPos(screen_x - ImGui::GetWindowPos().x); }

// A pill switch as in the mockup: white track with a black knob when on, outline with a grey knob when off.
bool toggle_switch(const char* id, bool on, bool enabled, float scale)
{
    const ImVec2 size(40.f * scale, 24.f * scale);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, size) && enabled;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float r = size.y * 0.5f;
    const ImU32 track = !enabled ? COL_OUTLINE : on ? COL_TEXT : COL_OUTLINE;
    dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), track, r);
    const float kr = 9.f * scale;
    const float kx = on ? p.x + size.x - 3.f * scale - kr : p.x + 3.f * scale + kr;
    dl->AddCircleFilled(ImVec2(kx, p.y + r), kr, on ? IM_COL32(10, 10, 11, 255) : COL_TEXT_MUTED, 20);
    return clicked;
}

// One row: name, a soft line under it, and a switch at the right edge.
bool toggle_row(const std::string& name, const std::string& sub, const char* id, bool on, bool enabled, float width, float scale)
{
    const float  sw = 40.f * scale;
    const ImVec2 p  = ImGui::GetCursorScreenPos();
    push_wrap_at(p.x + width - sw - 12.f * scale);
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(enabled ? COL_TEXT : COL_TEXT_MUTED));
    ImGui::TextUnformatted(name.c_str());
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
    ImGui::TextWrapped("%s", sub.c_str());
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    const float end_y = ImGui::GetCursorScreenPos().y;
    ImGui::SetCursorScreenPos(ImVec2(p.x + width - sw, p.y + std::max(0.f, (end_y - p.y - 24.f * scale) * 0.5f)));
    const bool clicked = toggle_switch(id, on, enabled, scale);
    ImGui::SetCursorScreenPos(ImVec2(p.x, std::max(end_y, ImGui::GetCursorScreenPos().y) + 6.f * scale));
    ImGui::Dummy(ImVec2(0.f, 0.f));
    return clicked;
}

// Opens the Settings window on `tab`, after the frame.
void open_all_settings(const char* tab = "")
{
    after_frame([tab = std::string(tab)] { SettingsWindow::open(tab); });
}

} // namespace

bool FloatingMenu::enabled()
{
    return wxGetApp().app_config != nullptr && wxGetApp().app_config->get_bool(CONFIG_KEY);
}

FloatingMenu& FloatingMenu::instance()
{
    static FloatingMenu menu;
    return menu;
}

// Layout string: "<dock0> <x0> <y0> <split> <dock1> <x1> <y1>", docks as 0 left, 1 right, 2 free,
// positions in DIP. A missing or malformed value keeps the default (one panel docked left).
void FloatingMenu::load_layout()
{
    m_loaded = true;
    if (wxGetApp().app_config == nullptr)
        return;
    std::istringstream in(wxGetApp().app_config->get(LAYOUT_KEY));
    int   d0 = 0, split = 0, d1 = 2;
    float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
    if (!(in >> d0 >> x0 >> y0 >> split >> d1 >> x1 >> y1))
        return;
    auto dock = [](int d) { return d == 1 ? Dock::Right : d == 2 ? Dock::Free : Dock::Left; };
    m_panels[0] = Panel{ dock(d0), x0, y0 };
    m_panels[1] = Panel{ dock(d1), x1, y1, 0.f, 1.0 };
    m_phase     = split != 0 ? Phase::Split : Phase::Whole;
}

void FloatingMenu::save_layout() const
{
    if (wxGetApp().app_config == nullptr)
        return;
    auto d = [](Dock dock) { return dock == Dock::Right ? 1 : dock == Dock::Free ? 2 : 0; };
    std::ostringstream out;
    out << d(m_panels[0].dock) << ' ' << m_panels[0].fx << ' ' << m_panels[0].fy << ' ' << (m_phase == Phase::Split ? 1 : 0)
        << ' ' << d(m_panels[1].dock) << ' ' << m_panels[1].fx << ' ' << m_panels[1].fy;
    wxGetApp().app_config->set(LAYOUT_KEY, out.str());
}

float FloatingMenu::left_inset(float y0, float y1) const
{
    if (!enabled())
        return 0.f;
    float inset = 0.f;
    for (int i = 0; i < m_drawn_count; ++i) {
        const Rect& r = m_drawn[i];
        if (r.x < MARGIN * m_drawn_scale + 1.f && r.y < y1 && r.y + r.h > y0)
            inset = std::max(inset, r.x + r.w + MARGIN * m_drawn_scale);
    }
    return inset;
}

void FloatingMenu::update_timeline(double now)
{
    m_animating = false;
    m_shake_x = m_shake_y = 0.f;

    if (m_hold_start >= 0.0) {
        m_hold_progress = float(std::min(1.0, (now - m_hold_start) / HOLD_TIME));
        m_animating     = true;
        if (m_hold_progress >= 1.f) {
            m_hold_start    = -1.0;
            m_hold_progress = 0.f;
            m_phase         = Phase::Cutting;
            m_phase_start   = now;
        }
    } else
        m_hold_progress = 0.f;

    if (m_phase == Phase::Cutting) {
        const double t = now - m_phase_start;
        shake_at(float(t / CUT_TIME), m_shake_x, m_shake_y);
        m_animating = true;
        if (t >= CUT_TIME) {
            m_phase       = Phase::Split;
            m_phase_start = now;
        }
    }
    for (Panel& p : m_panels) {
        if (p.anim_start < 0.0)
            continue;
        const double length = &p == &m_panels[1] && m_phase == Phase::Split && now - m_phase_start < SLIDE_TIME ? SLIDE_TIME : SNAP_TIME;
        if (now - p.anim_start < length)
            m_animating = true;
        else
            p.anim_start = -1.0;
    }
}

FloatingMenu::Rect FloatingMenu::target_rect(int idx, float cw, float ch, float scale) const
{
    const Panel& p = m_panels[idx];
    const float  m = MARGIN * scale;
    const float  w = std::min(PANEL_WIDTH * scale, std::max(0.f, cw * 0.5f - 2.f * m));
    const float  full_h = std::max(0.f, ch - 2.f * m);

    if (p.dock != Dock::Free) {
        // Two panels docked on one side sit next to each other; the one docked first keeps the edge.
        const Panel& other = m_panels[1 - idx];
        const bool   inner = m_phase == Phase::Split && other.dock == p.dock && other.docked_at < p.docked_at;
        const float  shift = inner ? w + GAP * scale : 0.f;
        const float  x     = p.dock == Dock::Left ? m + shift : cw - m - w - shift;
        return { x, m, w, full_h };
    }
    const float h = p.content_h > 0.f ? std::min(p.content_h, full_h) : full_h;
    const float x = std::clamp(p.fx * scale, m, std::max(m, cw - m - w));
    const float y = std::clamp(p.fy * scale, m, std::max(m, ch - m - h));
    return { x, y, w, h };
}

FloatingMenu::Rect FloatingMenu::current_rect(int idx, float cw, float ch, float scale, double now) const
{
    const Rect   to = target_rect(idx, cw, ch, scale);
    const Panel& p  = m_panels[idx];
    if (p.anim_start < 0.0)
        return to;
    const double length = idx == 1 && m_phase == Phase::Split && now - m_phase_start < SLIDE_TIME ? SLIDE_TIME : SNAP_TIME;
    const float  t      = ease_out_cubic(float((now - p.anim_start) / length));
    const Rect&  a      = p.anim_from;
    return { a.x + (to.x - a.x) * t, a.y + (to.y - a.y) * t, a.w + (to.w - a.w) * t, a.h + (to.h - a.h) * t };
}

void FloatingMenu::snap(int idx, const Rect& dropped, float cw, float scale, double now)
{
    Panel& p = m_panels[idx];
    if (dropped.x <= SNAP_ZONE * scale)
        p.dock = Dock::Left;
    else if (dropped.x + dropped.w >= cw - SNAP_ZONE * scale)
        p.dock = Dock::Right;
    else
        return; // stays free where it was dropped
    p.docked_at  = now;
    p.anim_from  = dropped;
    p.anim_start = now;
}

void FloatingMenu::begin_panel(const char* name, const Rect& r, float scale)
{
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::SetNextWindowPos(ImVec2(r.x, r.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(r.w, r.h), ImGuiCond_Always);
    ImGui::Begin(name, nullptr, flags);

    // The chrome goes into the window's own draw list, so of two overlapping panels the one in front hides
    // the other one completely. The soft shadow reaches past the window, hence the full-screen clip.
    ImDrawList*  dl = ImGui::GetWindowDrawList();
    const ImVec2 a(r.x, r.y), b(r.x + r.w, r.y + r.h);
    dl->PushClipRectFullScreen();
    for (int i = 4; i >= 1; --i) {
        const float g = float(i) * 6.f * scale;
        dl->AddRectFilled(ImVec2(a.x - g, a.y - g + 12.f * scale), ImVec2(b.x + g, b.y + g + 12.f * scale),
                          IM_COL32(0, 0, 0, 22), (ROUNDING + g / scale) * scale);
    }
    dl->AddRectFilled(a, b, COL_PANEL, ROUNDING * scale);
    dl->AddRect(a, b, COL_PANEL_BORDER, ROUNDING * scale, 0, std::max(1.f, scale));
    dl->PopClipRect();
}

bool FloatingMenu::draw_grip(const char* id, const Rect& r, float scale, bool split)
{
    const ImVec2 size(200.f * scale, 24.f * scale);
    const ImVec2 pos(r.x + (r.w - size.x) * 0.5f, r.y);
    ImGui::SetCursorScreenPos(pos);
    // The button's own result (press and release over it) is what "join" uses: IsItemClicked() tests the
    // press alone, which the canvas can deliver in the same frame as the release and then misses.
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();

    if (!split) {
        if (ImGui::IsItemActivated())
            m_hold_start = now_seconds();
        if (!ImGui::IsItemActive() && m_hold_start >= 0.0)
            m_hold_start = -1.0; // released early: cancel, as the mockup's onMouseUp/onMouseLeave do
    }

    // TRN Hint on the top edge of the floating menu. Holding it splits the menu into two panels.
    const std::string text = split ? _u8L("join") : (m_hold_start >= 0.0 ? _u8L("keep holding") : _u8L("hold to split"));
    ImDrawList*       dl   = ImGui::GetWindowDrawList();
    const ImVec2      ts   = ImGui::CalcTextSize(text.c_str());
    const ImU32       col  = hovered || m_hold_start >= 0.0 ? COL_TEXT : COL_TEXT_MUTED;
    const float       cy   = pos.y + size.y * 0.5f;
    const float       cx   = pos.x + size.x * 0.5f;
    dl->AddText(ImVec2(cx - ts.x * 0.5f, cy - ts.y * 0.5f), col, text.c_str());

    if (!split) {
        // Two dashed lines either side of the hint; they fill white from the outside in while held.
        const float len = 36.f * scale, gap = 8.f * scale;
        for (int s = -1; s <= 1; s += 2) {
            const float x0 = s < 0 ? cx - ts.x * 0.5f - gap - len : cx + ts.x * 0.5f + gap;
            for (float x = x0; x < x0 + len; x += 4.f * scale)
                dl->AddLine(ImVec2(x, cy), ImVec2(std::min(x + 2.f * scale, x0 + len), cy), COL_DASH, std::max(1.f, scale));
            if (m_hold_progress > 0.f) {
                const float fill = len * m_hold_progress;
                const float fx0  = s < 0 ? x0 : x0 + len - fill;
                dl->AddLine(ImVec2(fx0, cy), ImVec2(fx0 + fill, cy), IM_COL32(255, 255, 255, 255), std::max(1.f, scale));
            }
        }
    }
    return clicked;
}

void FloatingMenu::draw_header(int idx, const Rect& r, float cw, float ch, float scale, double now)
{
    Panel&        p     = m_panels[idx];
    ImGuiWrapper& imgui = *wxGetApp().imgui();

    // The dock button sends the panel to the other side of the canvas from where its centre is.
    const bool        on_left = r.x + r.w * 0.5f < cw * 0.5f;
    const std::string dock    = on_left ? _u8L("Dock right") : _u8L("Dock left");
    const ImVec2      ds      = ImGui::CalcTextSize(dock.c_str());
    const float       dock_w  = ds.x + 2.f * ImGui::GetStyle().FramePadding.x;
    const float       line_h  = ImGui::GetFrameHeight();
    const ImVec2      start   = ImGui::GetCursorScreenPos();
    const float       avail   = ImGui::GetContentRegionAvail().x;

    // Everything on the title row but the dock button is the drag handle.
    ImGui::InvisibleButton(idx == 0 ? "##slyce_drag_main" : "##slyce_drag_second", ImVec2(std::max(1.f, avail - dock_w - 8.f * scale), line_h));
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.f)) {
        if (m_dragging != idx) {
            // Leaving a dock: keep the panel under the cursor, then let it settle to its free height.
            m_dragging   = idx;
            p.anim_from  = r;
            p.anim_start = now;
            p.dock       = Dock::Free;
            p.fx         = r.x / scale;
            p.fy         = r.y / scale;
        }
        p.fx += io.MouseDelta.x / scale;
        p.fy += io.MouseDelta.y / scale;
        m_animating = true;
    }
    if (m_dragging == idx && !ImGui::IsItemActive()) {
        m_dragging = -1;
        snap(idx, target_rect(idx, cw, ch, scale), cw, scale, now);
        save_layout();
    }
    if (ImGui::IsItemHovered() || m_dragging == idx)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);

    const std::string title = idx == 0 ? std::string("Slyce") :
                                         // TRN Title of the second panel after the floating menu is split. %1% is the plate number.
                                         Slic3r::format(_u8L("Plate %1%"), 1);
    imgui.push_slyce_heading_font();
    ImGui::GetWindowDrawList()->AddText(ImVec2(start.x, start.y + (line_h - ImGui::GetTextLineHeight()) * 0.5f), COL_TEXT, title.c_str());
    imgui.pop_slyce_heading_font();

    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - dock_w);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, to_vec4(COL_HOVER));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, to_vec4(COL_SELECTED));
    if (ImGui::Button((dock + (idx == 0 ? "##dock_main" : "##dock_second")).c_str())) {
        p.anim_from  = r;
        p.anim_start = now;
        p.dock       = on_left ? Dock::Right : Dock::Left;
        p.docked_at  = now;
        save_layout();
    }
    ImGui::PopStyleColor(3);
    ImGui::Dummy(ImVec2(0.f, 6.f * scale));
}

void FloatingMenu::draw_tabs(float scale)
{
    MainFrame* frame = wxGetApp().mainframe;
    if (frame == nullptr)
        return;
    const wxString current = frame->slyce_current_tab();

    struct Tab { const char* id; std::string label; };
    std::vector<Tab> main_tabs, more_tabs;
#ifdef SLIC3R_CAD
    main_tabs.push_back({ TAB_ID_DESIGN, _u8L("Design") });
#endif
    main_tabs.push_back({ TAB_ID_PREPARE, _u8L("Prepare") });
    main_tabs.push_back({ TAB_ID_PREVIEW, _u8L("Preview") });
    main_tabs.push_back({ TAB_ID_SIMULATE, _u8L("Simulate") });
    main_tabs.push_back({ TAB_ID_MONITOR, _u8L("Device") });
    more_tabs.push_back({ TAB_ID_HOME, _u8L("Home") });
    more_tabs.push_back({ TAB_ID_PROJECT, _u8L("Project") });
    more_tabs.push_back({ TAB_ID_CALIBRATION, _u8L("Calibration") });
    more_tabs.push_back({ TAB_ID_MULTI_DEVICE, _u8L("Multi-device") });

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.f * scale, 4.f * scale));
    // A tab that does not fit on the row goes to the next one (Design, Prepare, Preview, Simulate and Device can
    // be wider than the menu).
    const float row_right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    auto same_line_if_fits = [&](const std::string& label) {
        const float w = ImGui::CalcTextSize(label.c_str()).x + 16.f * scale;
        if (ImGui::GetItemRectMax().x + 4.f * scale + w <= row_right)
            ImGui::SameLine();
    };
    bool first = true;
    for (const Tab& tab : main_tabs) {
        if (!frame->slyce_has_tab(tab.id))
            continue;
        if (!first)
            same_line_if_fits(tab.label);
        first = false;
        if (flat_button(tab.label + "##tab_" + tab.id, current == tab.id, scale) && current != tab.id)
            select_tab(tab.id);
        if (WorkspaceWindow::key_for_tab(tab.id) == nullptr)
            continue;
        if (WorkspaceWindow::is_detached(tab.id)) {
            // A dot on the chip of a workspace that is in its own window.
            const ImVec2 dot(ImGui::GetItemRectMax().x - 4.f * scale, ImGui::GetItemRectMin().y + 4.f * scale);
            ImGui::GetWindowDrawList()->AddCircleFilled(dot, 2.5f * scale, COL_TEXT_SOFT);
        } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 8.f * scale))
            m_drag_tab = tab.id;
    }
    // A chip dragged out of the menu follows the pointer; dropped outside the menu, it opens its window there.
    if (!m_drag_tab.empty()) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            for (const Tab& tab : main_tabs) {
                if (m_drag_tab != tab.id)
                    continue;
                const ImVec2 text = ImGui::CalcTextSize(tab.label.c_str());
                const ImVec2 a(mouse.x + 8.f * scale, mouse.y + 8.f * scale);
                const ImVec2 b(a.x + text.x + 16.f * scale, a.y + text.y + 10.f * scale);
                ImDrawList*  fg = ImGui::GetForegroundDrawList();
                fg->AddRectFilled(a, b, COL_SELECTED, 8.f * scale);
                fg->AddRect(a, b, COL_PANEL_BORDER, 8.f * scale);
                fg->AddText(ImVec2(a.x + 8.f * scale, a.y + 5.f * scale), COL_TEXT, tab.label.c_str());
            }
            m_animating = true;
        } else {
            const ImVec2 pos     = ImGui::GetWindowPos();
            const ImVec2 size    = ImGui::GetWindowSize();
            const bool   outside = mouse.x < pos.x || mouse.y < pos.y || mouse.x > pos.x + size.x || mouse.y > pos.y + size.y;
            if (outside && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
                if (const char* key = WorkspaceWindow::key_for_tab(wxString::FromUTF8(m_drag_tab.c_str())))
                    after_frame([key = std::string(key), at = wxGetMousePosition()] { WorkspaceWindow::detach(key, at); });
            m_drag_tab.clear();
        }
    }
    bool more_selected = false;
    for (const Tab& tab : more_tabs)
        more_selected |= current == tab.id;
    same_line_if_fits("...");
    if (flat_button("...##slyce_more_tabs", more_selected, scale))
        ImGui::OpenPopup("##slyce_more_popup");
    ImGui::PopStyleVar();

    // The "..." list: a small panel in the menu's own style.
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.f * scale, 6.f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.f * scale, 2.f * scale));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, to_vec4(COL_PANEL));
    ImGui::PushStyleColor(ImGuiCol_Border, to_vec4(COL_PANEL_BORDER));
    if (ImGui::BeginPopup("##slyce_more_popup")) {
        // Workspaces that can move to their own window and are not in one: key and entry text.
        std::vector<std::pair<const char*, std::string>> openable;
        for (const Tab& tab : main_tabs) {
            const char* key = WorkspaceWindow::key_for_tab(tab.id);
            if (key != nullptr && frame->slyce_has_tab(tab.id) && !WorkspaceWindow::is_detached(tab.id))
                // TRN Entry of the floating menu's "..." list. %1% is a page name, "Device" or "Simulate".
                openable.emplace_back(key, Slic3r::format(_u8L("Open %1% in its own window"), tab.label));
        }
        float w = 150.f * scale;
        for (const auto& entry : openable)
            w = std::max(w, ImGui::CalcTextSize(entry.second.c_str()).x + 16.f * scale);
        auto item = [w, scale](const std::string& label, bool sel) {
            ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));
            ImGui::PushStyleColor(ImGuiCol_Button, sel ? to_vec4(COL_SELECTED) : ImVec4(0.f, 0.f, 0.f, 0.f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, to_vec4(COL_HOVER));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, to_vec4(COL_SELECTED));
            ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(sel ? COL_TEXT : COL_TEXT_SOFT));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
            const bool clicked = ImGui::Button(label.c_str(), ImVec2(w, 30.f * scale));
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(4);
            return clicked;
        };
        for (const Tab& tab : more_tabs) {
            if (frame->slyce_has_tab(tab.id) && item(tab.label + "##more_" + tab.id, current == tab.id)) {
                select_tab(tab.id);
                ImGui::CloseCurrentPopup();
            }
        }
        for (const auto& [key, label] : openable) {
            if (item(label + "##open_" + key, false)) {
                after_frame([key = std::string(key)] { WorkspaceWindow::detach(key); });
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);
    ImGui::Dummy(ImVec2(0.f, 6.f * scale));
}

void FloatingMenu::draw_section_label(const std::string& text) const
{
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}

void FloatingMenu::draw_main_contents(float scale)
{
    const PresetBundle* bundle = wxGetApp().preset_bundle;

    section(scale, [&](float) {
        draw_section_label(_u8L("Printer"));
        if (bundle == nullptr)
            return;
        ImGui::TextUnformatted(bundle->printers.get_edited_preset().name.c_str());
        // Nozzle and plate under the name, as in the mockup.
        std::string sub;
        if (const auto* nozzle = bundle->printers.get_edited_preset().config.option<ConfigOptionFloats>("nozzle_diameter"); nozzle && !nozzle->values.empty())
            sub = format(_u8L("%1% mm nozzle"), float_to_string_decimal_point(nozzle->values.front(), 2));
        if (!sub.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
            ImGui::TextUnformatted(sub.c_str());
            ImGui::PopStyleColor();
        }
    });

    section(scale, [&](float) {
        draw_section_label(_u8L("Filament"));
        const std::vector<std::string> names = filament_names();
        for (size_t i = 0; i < names.size(); ++i) {
            const ImVec2 p  = ImGui::GetCursorScreenPos();
            const float  lh = ImGui::GetTextLineHeight();
            const ImVec2 dot(p.x + 5.f * scale, p.y + lh * 0.5f);
            ImGui::GetWindowDrawList()->AddCircleFilled(dot, 5.f * scale, filament_colour(i), 16);
            // A faint ring keeps black and very dark filaments visible on the graphite panel.
            ImGui::GetWindowDrawList()->AddCircle(dot, 5.f * scale, IM_COL32(255, 255, 255, 60), 16, std::max(1.f, scale));
            ImGui::SetCursorScreenPos(ImVec2(p.x + 20.f * scale, p.y));
            ImGui::TextUnformatted(names[i].c_str());
            // Under the name, so a long filament name never pushes it out of the panel.
            ImGui::SetCursorScreenPos(ImVec2(p.x + 20.f * scale, ImGui::GetCursorScreenPos().y));
            ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
            // TRN Placeholder for the grams left on a spool, which is not tracked yet (decision 0016).
            ImGui::TextUnformatted(_u8L("grams left: not tracked yet").c_str());
            ImGui::PopStyleColor();
        }
    });

    const DynamicPrintConfig* cfg = process_config();
    if (cfg == nullptr)
        return;

    section(scale, [&](float width) {
        draw_section_label(_u8L("Print style"));
        struct Style { PrintStyle id; std::string name; std::string note; bool ready; };
        const std::vector<Style> styles {
            { PrintStyle::Standard,  _u8L("Standard"),   _u8L("Flat layers, every setting available."), true },
            { PrintStyle::FuzzySkin, _u8L("Fuzzy skin"), _u8L("Textured outer walls; set depth and spacing."), true },
            { PrintStyle::Vase,      _u8L("Vase"),       _u8L("One continuous spiral wall, no seam."), true },
            // TRN Print style. Curved (non-planar) layers come with the engine work; the tile is shown disabled until then.
            { PrintStyle::NonPlanar, _u8L("Non-planar"), _u8L("Curved layers. Not in the engine yet."), false },
            { PrintStyle::IronedTop, _u8L("Ironed top"), _u8L("Smooth top surfaces with a second hot pass."), true },
        };
        const PrintStyle cur  = current_style(*cfg);
        const float      gap  = 6.f * scale;
        const float      tile = (width - 2.f * gap) / 3.f;
        std::string      note;
        for (size_t i = 0; i <= styles.size(); ++i) {
            if (i % 3 != 0)
                ImGui::SameLine(0.f, gap);
            const bool more = i == styles.size();
            const bool on   = !more && styles[i].id == cur;
            const bool ok   = more || styles[i].ready;
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f * scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
            ImGui::PushStyleColor(ImGuiCol_Border, to_vec4(on ? COL_TEXT : COL_OUTLINE));
            ImGui::PushStyleColor(ImGuiCol_Button, on ? to_vec4(COL_TEXT) : ImVec4(0.f, 0.f, 0.f, 0.f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? to_vec4(COL_TEXT) : to_vec4(ok ? COL_HOVER : COL_SECTION));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, on ? to_vec4(COL_TEXT) : to_vec4(ok ? COL_SELECTED : COL_SECTION));
            ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4(0.04f, 0.04f, 0.04f, 1.f) : to_vec4(ok ? COL_TEXT_SOFT : COL_TEXT_MUTED));
            const std::string label = (more ? _u8L("More…") : styles[i].name) + "##slyce_style_" + std::to_string(i);
            const bool clicked = ImGui::Button(label.c_str(), ImVec2(tile, 32.f * scale));
            if (ImGui::IsItemHovered())
                note = more ? _u8L("Every style and setting, searchable.") : styles[i].note;
            ImGui::PopStyleColor(5);
            ImGui::PopStyleVar(2);
            if (clicked && more)
                open_all_settings("Styles");
            else if (clicked && ok && !on)
                set_process_values(style_values(styles[i].id));
        }
        if (note.empty())
            for (const Style& s : styles)
                if (s.id == cur)
                    note = s.note;
        ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
        push_wrap_at(ImGui::GetCursorScreenPos().x + width);
        ImGui::TextWrapped("%s", note.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    });

    section(scale, [&](float width) {
        // TRN Section title of the floating menu; %1% is the name of the process preset.
        const std::string link  = _u8L("All settings");
        const float       lw    = ImGui::CalcTextSize(link.c_str()).x;
        const float       x0    = ImGui::GetCursorScreenPos().x;
        const float       row_y = ImGui::GetCursorScreenPos().y;
        // The label wraps short of the link, so a long preset name never runs into it.
        push_wrap_at(x0 + width - lw - 12.f * scale);
        ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
        ImGui::TextWrapped("%s", format(_u8L("Process · %1%"), bundle->prints.get_edited_preset().name).c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        const float after_y = ImGui::GetCursorScreenPos().y;
        {
            // "All settings" at the right end of the label row, as a quiet link.
            ImGui::SetCursorScreenPos(ImVec2(x0 + width - lw, row_y));
            ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(ImGui::IsMouseHoveringRect(ImVec2(x0 + width - lw, row_y),
                ImVec2(x0 + width, row_y + ImGui::GetTextLineHeight())) ? COL_TEXT : COL_TEXT_SOFT));
            ImGui::TextUnformatted(link.c_str());
            ImGui::PopStyleColor();
            if (ImGui::IsItemClicked())
                open_all_settings();
            ImGui::SetCursorScreenPos(ImVec2(x0, std::max(after_y, ImGui::GetCursorScreenPos().y)));
        }
        const bool raft = cfg->opt_int("raft_layers") > 0;
        // TRN Subtitle of the "Raft + brim" switch. %1% is the number of raft layers, %2% the brim width in mm.
        const std::string raft_sub = raft ? format(_u8L("%1% raft layers · %2% mm brim"), cfg->opt_int("raft_layers"),
                                                   float_to_string_decimal_point(cfg->opt_float("brim_width"), 1))
                                          : _u8L("2 layers · 10 mm brim around the raft");
        if (toggle_row(_u8L("Raft + brim"), raft_sub, "##slyce_raft", raft, true, width, scale)) {
            DynamicPrintConfig v;
            v.set_key_value("raft_layers", new ConfigOptionInt(raft ? 0 : 2));
            v.set_key_value("brim_type", new ConfigOptionEnum<BrimType>(raft ? btAutoBrim : btOuterOnly));
            if (!raft)
                v.set_key_value("brim_width", new ConfigOptionFloat(10.));
            set_process_values(std::move(v));
        }
        // TRN Switch for an engine feature that is not built yet (decision 0013).
        toggle_row(_u8L("Wave overhangs"), _u8L("Flat overhangs, no support. Not in the engine yet."), "##slyce_wave", false, false, width, scale);
        const bool support = cfg->opt_bool("enable_support");
        const bool tree    = !support || is_tree(cfg->opt_enum<SupportType>("support_type"));
        const bool plate   = !support || cfg->opt_bool("support_on_build_plate_only");
        // TRN Subtitles of the "Supports" switch: the support type, and whether supports stand only on the build plate.
        const std::string support_sub = tree ? (plate ? _u8L("Tree · build plate only") : _u8L("Tree · everywhere"))
                                             : (plate ? _u8L("Normal · build plate only") : _u8L("Normal · everywhere"));
        if (toggle_row(_u8L("Supports"), support_sub, "##slyce_support", support, true, width, scale)) {
            DynamicPrintConfig v;
            v.set_key_value("enable_support", new ConfigOptionBool(!support));
            if (!support) {
                v.set_key_value("support_type", new ConfigOptionEnum<SupportType>(stTreeAuto));
                v.set_key_value("support_on_build_plate_only", new ConfigOptionBool(true));
            }
            set_process_values(std::move(v));
        }
    });
}

void FloatingMenu::draw_secondary_contents(float scale)
{
    section(scale, [&](float) {
        draw_section_label(_u8L("Estimate"));
        ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
        ImGui::TextUnformatted(_u8L("Slice to see time and filament.").c_str());
        ImGui::PopStyleColor();
    });
}

void FloatingMenu::draw_slice_row(const Rect& r, float scale, bool at_bottom)
{
    MainFrame* frame = wxGetApp().mainframe;
    if (frame == nullptr)
        return;
    const float btn_h = 44.f * scale;
    const float gap   = 8.f * scale;
    const float pad   = ImGui::GetStyle().WindowPadding.x;
    if (at_bottom)
        ImGui::SetCursorScreenPos(ImVec2(r.x + pad, r.y + r.h - pad - btn_h));
    const float avail   = r.w - 2.f * pad;
    const float print_w = std::round(avail * 0.42f);

    const bool        can_slice = frame->slyce_can_slice();
    const bool        can_print = frame->slyce_can_print();
    const std::string print     = into_u8(frame->slyce_print_label());

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
    // Slice: the one white control of the menu. ImGui 1.83 has no disabled state, so it is drawn dimmed.
    ImGui::PushStyleColor(ImGuiCol_Button, can_slice ? ImVec4(1.f, 1.f, 1.f, 1.f) : to_vec4(COL_OUTLINE));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, can_slice ? ImVec4(.88f, .88f, .88f, 1.f) : to_vec4(COL_OUTLINE));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, can_slice ? ImVec4(.78f, .78f, .78f, 1.f) : to_vec4(COL_OUTLINE));
    ImGui::PushStyleColor(ImGuiCol_Text, can_slice ? ImVec4(0.04f, 0.04f, 0.04f, 1.f) : to_vec4(COL_TEXT_MUTED));
    if (ImGui::Button((_u8L("Slice plate") + "##slyce_slice").c_str(), ImVec2(avail - print_w - gap, btn_h)) && can_slice)
        after_frame([] { if (MainFrame* f = wxGetApp().mainframe) f->slyce_slice(); });
    ImGui::PopStyleColor(4);

    ImGui::SameLine(0.f, gap);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, std::max(1.f, scale));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, to_vec4(can_print ? COL_HOVER : IM_COL32(0, 0, 0, 0)));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, to_vec4(can_print ? COL_SELECTED : IM_COL32(0, 0, 0, 0)));
    ImGui::PushStyleColor(ImGuiCol_Border, to_vec4(COL_OUTLINE));
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(can_print ? COL_TEXT : COL_TEXT_MUTED));
    if (ImGui::Button((print + "##slyce_print").c_str(), ImVec2(print_w, btn_h)) && can_print)
        after_frame([] { if (MainFrame* f = wxGetApp().mainframe) f->slyce_print(); });
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
}

void FloatingMenu::render(GLCanvas3D& canvas)
{
    if (!m_loaded)
        load_layout();

    const double now = now_seconds();
    const Phase  before = m_phase;
    update_timeline(now);

    const Size  cnv   = canvas.get_canvas_size();
    const float cw    = float(cnv.get_width());
    const float ch    = float(cnv.get_height());
    // ImGui works in physical pixels; the mockup's sizes are DIP at a 15 px body font.
    const float scale = wxGetApp().imgui()->get_font_size() / 15.f;

    if (before == Phase::Cutting && m_phase == Phase::Split) {
        // The second panel comes out from behind the first and settles beside it, on the side with more room.
        const Rect r0    = target_rect(0, cw, ch, scale);
        Panel&     p1    = m_panels[1];
        const bool right = r0.x + r0.w * 0.5f < cw * 0.5f;
        p1.dock       = Dock::Free;
        p1.content_h  = 0.f;
        p1.fx         = (right ? r0.x + r0.w + GAP * scale : r0.x - GAP * scale - r0.w) / scale;
        // Below the in-canvas toolbar, which runs along the top edge.
        p1.fy         = std::max(r0.y / scale, TOOLBAR_CLEARANCE);
        p1.anim_from  = r0;
        p1.anim_start = now;
        save_layout();
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.f * scale, 30.f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, std::max(1.f, scale));
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, to_vec4(COL_HOVER));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, to_vec4(COL_SELECTED));
    ImGui::PushStyleColor(ImGuiCol_Border, to_vec4(COL_OUTLINE));

    const bool split = m_phase == Phase::Split;
    // The screen shake moves the panels with the scene.
    auto shaken = [&](Rect r) { r.x += m_shake_x * scale; r.y += m_shake_y * scale; return r; };

    // Draw order puts the panel being dragged in front.
    const int count = split ? 2 : 1;
    int order[2] = { 0, 1 };
    if (split && m_dragging == 0)
        std::swap(order[0], order[1]);

    m_drawn_count = count;
    m_drawn_scale = scale;
    for (int k = 0; k < count; ++k) {
        const int  idx = order[k];
        const Rect r   = shaken(current_rect(idx, cw, ch, scale, now));
        m_drawn[idx]   = r;
        begin_panel(idx == 0 ? "##slyce_menu_main" : "##slyce_menu_second", r, scale);
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        if (draw_grip(idx == 0 ? "##slyce_grip_main" : "##slyce_grip_second", r, scale, split) && split) {
            m_phase = Phase::Whole;
            save_layout();
        }
        ImGui::SetCursorScreenPos(cursor);
        draw_header(idx, r, cw, ch, scale, now);

        const bool docked = m_panels[idx].dock != Dock::Free;
        if (idx == 0) {
            draw_tabs(scale);
            draw_main_contents(scale);
            draw_slice_row(r, scale, docked);
        } else
            draw_secondary_contents(scale);
        m_panels[idx].content_h = ImGui::GetCursorPosY() + ImGui::GetStyle().WindowPadding.x;

        if (idx == 0 && m_phase == Phase::Cutting) {
            // The blade: a glowing white line down the middle, growing over 70% of its time, then fading.
            const float t     = float((now - m_phase_start) / BLADE_TIME);
            const float grow  = std::min(1.f, t / 0.7f);
            const float alpha = t <= 0.7f ? 1.f : std::max(0.f, 1.f - (t - 0.7f) / 0.3f);
            const float x     = r.x + r.w * 0.5f;
            ImDrawList* dl    = ImGui::GetForegroundDrawList();
            const ImVec2 a(x, r.y), b(x, r.y + r.h * grow);
            for (int i = 3; i >= 1; --i)
                dl->AddLine(a, b, IM_COL32(255, 255, 255, int(40 * alpha)), float(i) * 6.f * scale);
            dl->AddLine(a, b, IM_COL32(255, 255, 255, int(255 * alpha)), 2.f * scale);
        }
        ImGui::End();
    }

    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(4);
}

} } } // namespace Slic3r::GUI::Slyce
