// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <imgui/imgui.h>

#include "Theme.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

// While the Slyce look is on, gives an ImGui overlay window (the Preview legend, the G-code window) the
// floating menu's panel style: graphite, a faint white border, round corners. Construct it right before
// ImGui::Begin(); it pops what it pushed when it goes out of scope. Off, it does nothing.
class OverlayStyle
{
public:
    explicit OverlayStyle(float scale) : m_on(Theme::active())
    {
        if (!m_on)
            return;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.f * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(20 / 255.f, 20 / 255.f, 21 / 255.f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(1.f, 1.f, 1.f, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(44 / 255.f, 44 / 255.f, 46 / 255.f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(35 / 255.f, 35 / 255.f, 37 / 255.f, 1.f));
    }
    ~OverlayStyle()
    {
        if (!m_on)
            return;
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(2);
    }
    OverlayStyle(const OverlayStyle&) = delete;
    OverlayStyle& operator=(const OverlayStyle&) = delete;

private:
    bool m_on;
};

} } } // namespace Slic3r::GUI::Slyce
