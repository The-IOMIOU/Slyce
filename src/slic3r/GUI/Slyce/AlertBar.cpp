// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "AlertBar.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include <imgui/imgui.h>

#include "slic3r/GUI/GLCanvas3D.hpp"
#include "slic3r/GUI/GUI.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/ImGuiWrapper.hpp"
#include "slic3r/GUI/NotificationManager.hpp"
#include "slic3r/GUI/Plater.hpp"
#include "slic3r/GUI/format.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {

// Colours of the mockup's alert and notice.
const ImU32 RED         = IM_COL32(255, 69, 58, 255);   // #FF453A
const ImU32 RED_TITLE   = IM_COL32(255, 107, 97, 255);  // #FF6B61
const ImU32 RED_TEXT    = IM_COL32(229, 199, 196, 255); // #E5C7C4
const ImU32 RED_FILL    = IM_COL32(42, 18, 17, 245);
const ImU32 RED_BORDER  = IM_COL32(255, 69, 58, 128);
const ImU32 BLUE        = IM_COL32(10, 132, 255, 255);  // #0A84FF
const ImU32 BLUE_TEXT   = IM_COL32(191, 217, 255, 255); // #BFD9FF
const ImU32 BLUE_BORDER = IM_COL32(10, 132, 255, 100);
const ImU32 PANEL       = IM_COL32(20, 20, 21, 240);
const ImU32 MUTED       = IM_COL32(142, 142, 147, 255);

constexpr size_t MAX_SHOWN = 4;

ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// A small transparent "x"; true when clicked.
bool close_button(const std::string& id, float scale)
{
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.08f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.14f));
    ImGui::PushStyleColor(ImGuiCol_Text, v4(MUTED));
    const bool clicked = ImGui::Button(("x##" + id).c_str(), ImVec2(24.f * scale, 24.f * scale));
    ImGui::PopStyleColor(4);
    return clicked;
}

} // namespace

void render_alerts(GLCanvas3D& canvas)
{
    Plater* plater = wxGetApp().plater();
    if (plater == nullptr || plater->get_notification_manager() == nullptr)
        return;
    NotificationManager* nm     = plater->get_notification_manager();
    const auto           alerts = nm->slyce_alerts();
    if (alerts.empty())
        return;

    const Size  cnv   = canvas.get_canvas_size();
    const float cw    = float(cnv.get_width());
    const float scale = wxGetApp().imgui()->get_font_size() / 15.f;
    const float width = std::min(560.f * scale, cw - 2.f * 380.f * scale > 300.f * scale ? cw - 2.f * 380.f * scale : cw - 32.f * scale);
    const float x0    = (cw - width) * 0.5f;
    const float pad   = 12.f * scale;

    ImGui::SetNextWindowPos(ImVec2(x0, 72.f * scale), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(width, 0.f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f * scale, 8.f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
    ImGui::Begin("##slyce_alerts", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoScrollbar);

    // The window sizes itself over its first frames and the canvas draws only on demand, so ask for them:
    // without this a new card stays invisible until the mouse moves.
    static std::string last_shown;
    std::string        shown;
    for (const auto& a : alerts)
        shown += std::to_string(a.id) + ',';
    static int settle_frames = 0;
    if (shown != last_shown) {
        last_shown    = shown;
        settle_frames = 3;
    }
    if (settle_frames > 0) {
        --settle_frames;
        canvas.set_as_dirty();
        canvas.schedule_extra_frame(16);
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < alerts.size() && i < MAX_SHOWN; ++i) {
        const auto&       a   = alerts[i];
        const std::string id  = std::to_string(a.id);
        const ImVec2      top = ImGui::GetCursorScreenPos();
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);

        // Text column, leaving room for the button(s) on the right.
        const float btn_w  = a.action.empty() ? 0.f : ImGui::CalcTextSize(a.action.c_str()).x + 24.f * scale;
        const float text_x = top.x + pad + (a.error ? 0.f : 16.f * scale);
        const float text_r = top.x + width - pad - 24.f * scale - (btn_w > 0.f ? btn_w + 8.f * scale : 0.f);
        ImGui::SetCursorScreenPos(ImVec2(text_x, top.y + pad));
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(text_r - ImGui::GetWindowPos().x);
        if (a.error) {
            ImGui::PushStyleColor(ImGuiCol_Text, v4(RED_TITLE));
            // TRN Title of a red alert card in the 3D view (Slyce look); shown in capitals.
            ImGui::TextUnformatted(_u8L("ERROR").c_str());
            ImGui::PopStyleColor();
        }
        ImGui::PushStyleColor(ImGuiCol_Text, v4(a.error ? RED_TEXT : BLUE_TEXT));
        // The red card has its own title, so Orca's "Error:" line is left out of it.
        const std::string prefix = _u8L("Error:") + "\n";
        const bool        has_prefix = a.error && a.text.compare(0, prefix.size(), prefix) == 0;
        ImGui::TextWrapped("%s", a.text.c_str() + (has_prefix ? prefix.size() : 0));
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        const float bottom = std::max(ImGui::GetItemRectMax().y, top.y + 24.f * scale) + pad;
        const float mid    = (top.y + bottom) * 0.5f;

        // Buttons, centred on the card's height.
        float bx = top.x + width - pad - 24.f * scale;
        ImGui::SetCursorScreenPos(ImVec2(bx, mid - 12.f * scale));
        if (close_button(id, scale))
            wxGetApp().CallAfter([nm, aid = a.id] { nm->slyce_alert_close(aid); });
        if (btn_w > 0.f) {
            bx -= btn_w + 8.f * scale;
            ImGui::SetCursorScreenPos(ImVec2(bx, mid - 16.f * scale));
            ImGui::PushStyleColor(ImGuiCol_Button, a.error ? v4(RED) : ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, a.error ? ImVec4(1.f, 0.42f, 0.38f, 1.f) : ImVec4(1, 1, 1, 0.08f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, a.error ? ImVec4(0.85f, 0.22f, 0.18f, 1.f) : ImVec4(1, 1, 1, 0.14f));
            ImGui::PushStyleColor(ImGuiCol_Text, a.error ? ImVec4(0.04f, 0.04f, 0.04f, 1.f) : ImVec4(1, 1, 1, 1));
            if (ImGui::Button((a.action + "##act" + id).c_str(), ImVec2(btn_w, 32.f * scale)))
                wxGetApp().CallAfter([nm, aid = a.id] { nm->slyce_alert_action(aid); });
            ImGui::PopStyleColor(4);
        }

        // The card behind it.
        dl->ChannelsSetCurrent(0);
        const ImVec2 b(top.x + width, bottom);
        if (a.error) {
            dl->AddRectFilled(top, b, RED_FILL, 14.f * scale);
            dl->AddRect(top, b, RED_BORDER, 14.f * scale, 0, std::max(1.f, scale));
        } else {
            dl->AddRectFilled(top, b, PANEL, 14.f * scale);
            dl->AddRect(top, b, BLUE_BORDER, 14.f * scale, 0, std::max(1.f, scale));
            dl->AddCircleFilled(ImVec2(top.x + pad + 4.f * scale, top.y + pad + ImGui::GetTextLineHeight() * 0.5f), 4.f * scale, BLUE, 12);
        }
        dl->ChannelsMerge();
        ImGui::SetCursorScreenPos(ImVec2(top.x, bottom + 8.f * scale));
        ImGui::Dummy(ImVec2(width, 0.f));
    }
    if (alerts.size() > MAX_SHOWN) {
        ImGui::PushStyleColor(ImGuiCol_Text, v4(MUTED));
        // TRN Under the alert cards in the 3D view; %1% is how many more alerts there are.
        const size_t more = alerts.size() - MAX_SHOWN;
        ImGui::TextUnformatted(into_u8(format_wxstr(_L_PLURAL("%1% more alert", "%1% more alerts", more), more)).c_str());
        ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleVar(4);
}

} } } // namespace Slic3r::GUI::Slyce
