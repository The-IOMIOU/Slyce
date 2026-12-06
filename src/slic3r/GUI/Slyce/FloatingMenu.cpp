// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "FloatingMenu.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include <imgui/imgui.h>

#include "libslic3r/AppConfig.hpp"
#include "libslic3r/Config.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/format.hpp"
#include "slic3r/GUI/GLCanvas3D.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/ImGuiWrapper.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {

// Palette of the approved mockups (docs/ui/mockups/Main.dc.html). Neutral graphite, no tint;
// colour only for meaning. Moves into the theme table in the theme step.
const ImU32 COL_PANEL        = IM_COL32(20, 20, 21, 240);   // rgba(20,20,21,.94)
const ImU32 COL_PANEL_BORDER = IM_COL32(255, 255, 255, 20); // rgba(255,255,255,.08)
const ImU32 COL_SECTION      = IM_COL32(25, 25, 26, 255);   // #19191A
const ImU32 COL_TEXT         = IM_COL32(242, 242, 242, 255);// #F2F2F2
const ImU32 COL_TEXT_SOFT    = IM_COL32(161, 161, 166, 255);// #A1A1A6
const ImU32 COL_TEXT_MUTED   = IM_COL32(110, 110, 115, 255);// #6E6E73
const ImU32 COL_DASH         = IM_COL32(74, 74, 78, 255);   // #4A4A4E
const ImU32 COL_OUTLINE      = IM_COL32(44, 44, 46, 255);   // #2C2C2E

ImVec4 to_vec4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// Timings and sizes from the mockup, in seconds and DIP.
constexpr double HOLD_TIME    = 0.65;
constexpr double CUT_TIME     = 0.42; // shake length; the split panel appears after it
constexpr double BLADE_TIME   = 0.38;
constexpr double SLIDE_TIME   = 0.35;
constexpr double DOCK_TIME    = 0.25;
constexpr float  MARGIN       = 16.f;
constexpr float  PANEL_WIDTH  = 340.f;
constexpr float  ROUNDING     = 20.f;
constexpr float  SLIDE_FROM   = 160.f;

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

} // namespace

bool FloatingMenu::enabled()
{
    return wxGetApp().app_config != nullptr && wxGetApp().app_config->get_bool(CONFIG_KEY);
}

void FloatingMenu::update_timeline(double now)
{
    m_animating = false;
    m_shake_x = m_shake_y = 0.f;

    if (m_hold_start >= 0.0) {
        m_hold_progress = float(std::min(1.0, (now - m_hold_start) / HOLD_TIME));
        m_animating = true;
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
    if (m_phase == Phase::Split && now - m_phase_start < SLIDE_TIME)
        m_animating = true;
    if (m_dock_anim_start >= 0.0) {
        if (now - m_dock_anim_start < DOCK_TIME)
            m_animating = true;
        else
            m_dock_anim_start = -1.0;
    }
}

FloatingMenu::PanelRect FloatingMenu::panel_rect(Side side, float canvas_w, float canvas_h, float scale) const
{
    const float m = MARGIN * scale;
    const float w = std::min(PANEL_WIDTH * scale, std::max(0.f, canvas_w * 0.5f - 2.f * m));
    const float x = side == Side::Left ? m : canvas_w - m - w;
    return { x, m, w, std::max(0.f, canvas_h - 2.f * m) };
}

void FloatingMenu::draw_panel_chrome(const PanelRect& r, float scale) const
{
    ImDrawList*  dl = ImGui::GetBackgroundDrawList();
    const ImVec2 a(r.x, r.y), b(r.x + r.w, r.y + r.h);
    // Soft shadow: a few widening, fading rounded rects stand in for the CSS box-shadow.
    for (int i = 4; i >= 1; --i) {
        const float g = float(i) * 6.f * scale;
        dl->AddRectFilled(ImVec2(a.x - g, a.y - g + 12.f * scale), ImVec2(b.x + g, b.y + g + 12.f * scale),
                          IM_COL32(0, 0, 0, 22), (ROUNDING + g / scale) * scale);
    }
    dl->AddRectFilled(a, b, COL_PANEL, ROUNDING * scale);
    dl->AddRect(a, b, COL_PANEL_BORDER, ROUNDING * scale, 0, std::max(1.f, scale));
}

bool FloatingMenu::draw_grip(const char* id, const PanelRect& r, float scale, bool split)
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

void FloatingMenu::draw_section_label(const std::string& text) const
{
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}

namespace {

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

} // namespace

void FloatingMenu::draw_whole_contents(float scale)
{
    ImGuiWrapper& imgui = *wxGetApp().imgui();

    imgui.push_bold_font();
    ImGui::TextUnformatted("Slyce");
    imgui.pop_bold_font();

    // Dock toggle, right-aligned on the title row.
    const std::string dock = m_side == Side::Left ? _u8L("Dock right") : _u8L("Dock left");
    const ImVec2      ds   = ImGui::CalcTextSize(dock.c_str());
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ds.x - 2.f * ImGui::GetStyle().FramePadding.x);
    if (ImGui::Button(dock.c_str())) {
        m_dock_anim_start = now_seconds();
        m_dock_from_x     = ImGui::GetWindowPos().x;
        m_side            = m_side == Side::Left ? Side::Right : Side::Left;
    }
    ImGui::Dummy(ImVec2(0.f, 6.f * scale));

    section(scale, [&](float) {
        draw_section_label(_u8L("Printer"));
        std::string printer;
        if (const PresetBundle* bundle = wxGetApp().preset_bundle)
            printer = bundle->printers.get_edited_preset().name;
        ImGui::TextUnformatted(printer.c_str());
    });

    section(scale, [&](float) {
        draw_section_label(_u8L("Filament"));
        const std::vector<std::string> names = filament_names();
        for (size_t i = 0; i < names.size(); ++i) {
            const ImVec2 p  = ImGui::GetCursorScreenPos();
            const float  lh = ImGui::GetTextLineHeight();
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 5.f * scale, p.y + lh * 0.5f), 5.f * scale, filament_colour(i), 16);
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

    section(scale, [&](float) {
        draw_section_label(_u8L("Prototype"));
        ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_SOFT));
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted(_u8L("This floating menu is a prototype. Print styles, process toggles and Slice move here in the Prepare step.").c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    });
}

void FloatingMenu::draw_secondary_contents(float scale)
{
    ImGuiWrapper& imgui = *wxGetApp().imgui();
    imgui.push_bold_font();
    // TRN Title of the second panel after the floating menu is split. %1% is the plate number.
    ImGui::TextUnformatted(Slic3r::format(_u8L("Plate %1%"), 1).c_str());
    imgui.pop_bold_font();
    ImGui::Dummy(ImVec2(0.f, 6.f * scale));
    section(scale, [&](float) {
        draw_section_label(_u8L("Estimate"));
        ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT_MUTED));
        ImGui::TextUnformatted(_u8L("Slice to see time and filament.").c_str());
        ImGui::PopStyleColor();
    });
}

void FloatingMenu::render(GLCanvas3D& canvas)
{
    const double now = now_seconds();
    update_timeline(now);

    const Size  cnv   = canvas.get_canvas_size();
    const float cw    = float(cnv.get_width());
    const float ch    = float(cnv.get_height());
    // ImGui works in physical pixels; the mockup's sizes are DIP at a 15 px body font.
    const float scale = wxGetApp().imgui()->get_font_size() / 15.f;

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.f * scale, 36.f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, std::max(1.f, scale));
    ImGui::PushStyleColor(ImGuiCol_Text, to_vec4(COL_TEXT));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, to_vec4(IM_COL32(42, 42, 44, 255)));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, to_vec4(IM_COL32(58, 58, 60, 255)));
    ImGui::PushStyleColor(ImGuiCol_Border, to_vec4(COL_OUTLINE));

    auto place = [&](const char* name, PanelRect r) {
        r.x += m_shake_x * scale;
        r.y += m_shake_y * scale;
        ImGui::SetNextWindowPos(ImVec2(r.x, r.y), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(r.w, r.h), ImGuiCond_Always);
        draw_panel_chrome(r, scale);
        ImGui::Begin(name, nullptr, flags);
        return r;
    };

    PanelRect main_r = panel_rect(m_side, cw, ch, scale);
    if (m_dock_anim_start >= 0.0) {
        const float t = ease_out_cubic(float((now - m_dock_anim_start) / DOCK_TIME));
        main_r.x      = m_dock_from_x + (main_r.x - m_dock_from_x) * t;
    }

    const bool split = m_phase == Phase::Split;
    main_r           = place("##slyce_menu_main", main_r);
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    if (draw_grip("##slyce_grip_main", main_r, scale, split) && split)
        m_phase = Phase::Whole;
    ImGui::SetCursorScreenPos(cursor);
    draw_whole_contents(scale);

    if (m_phase == Phase::Cutting) {
        // The blade: a glowing white line down the middle, growing over 70% of its time, then fading.
        const float t     = float((now - m_phase_start) / BLADE_TIME);
        const float grow  = std::min(1.f, t / 0.7f);
        const float alpha = t <= 0.7f ? 1.f : std::max(0.f, 1.f - (t - 0.7f) / 0.3f);
        const float x     = main_r.x + main_r.w * 0.5f;
        ImDrawList* dl    = ImGui::GetForegroundDrawList();
        const ImVec2 a(x, main_r.y), b(x, main_r.y + main_r.h * grow);
        for (int i = 3; i >= 1; --i)
            dl->AddLine(a, b, IM_COL32(255, 255, 255, int(40 * alpha)), float(i) * 6.f * scale);
        dl->AddLine(a, b, IM_COL32(255, 255, 255, int(255 * alpha)), 2.f * scale);
    }
    ImGui::End();

    if (split) {
        const Side other = m_side == Side::Left ? Side::Right : Side::Left;
        PanelRect  r     = panel_rect(other, cw, ch, scale);
        const float t    = ease_out_cubic(float((now - m_phase_start) / SLIDE_TIME));
        // Slides in from the menu's side, as the mockup's fromL/fromR keyframes do.
        r.x += (other == Side::Right ? -1.f : 1.f) * SLIDE_FROM * scale * (1.f - t);
        r = place("##slyce_menu_second", r);
        const ImVec2 c2 = ImGui::GetCursorScreenPos();
        if (draw_grip("##slyce_grip_second", r, scale, true))
            m_phase = Phase::Whole;
        ImGui::SetCursorScreenPos(c2);
        draw_secondary_contents(scale);
        ImGui::End();
    }

    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(4);
}

} } } // namespace Slic3r::GUI::Slyce
