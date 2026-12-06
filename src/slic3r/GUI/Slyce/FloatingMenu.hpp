// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <string>

namespace Slic3r { namespace GUI {

class GLCanvas3D;

namespace Slyce {

// Prototype of the single floating menu that replaces the fixed sidebar (docs/ui, decision 0100).
// It is drawn with ImGui inside the 3D canvas, because wx child windows do not stack reliably over
// the GL canvas on GTK and Wayland. It docks left or right, and holding the middle of its top edge
// splits it into two panels with a blade cut and a short screen shake; "join" merges them again.
// The contents are placeholders: the real Prepare workspace lands in a later step.
class FloatingMenu
{
public:
    // App-config key of the Preferences switch. Off by default, and off leaves the canvas unchanged.
    static constexpr const char* CONFIG_KEY = "slyce_floating_menu";
    static bool enabled();

    // Called inside the canvas's ImGui frame (between new_frame and end_frame).
    void render(GLCanvas3D& canvas);

    // Screen-shake offset in physical pixels, y pointing down. Zero when not shaking.
    float shake_x() const { return m_shake_x; }
    float shake_y() const { return m_shake_y; }
    bool  is_shaking() const { return m_shake_x != 0.f || m_shake_y != 0.f; }
    // True while a hold, cut, slide or dock animation needs further frames.
    bool  is_animating() const { return m_animating; }

private:
    enum class Phase { Whole, Cutting, Split };
    enum class Side { Left, Right };

    struct PanelRect { float x, y, w, h; };

    void      update_timeline(double now);
    PanelRect panel_rect(Side side, float canvas_w, float canvas_h, float scale) const;
    void      draw_panel_chrome(const PanelRect& r, float scale) const;
    // Returns true when the grip was clicked (used for "join").
    bool      draw_grip(const char* id, const PanelRect& r, float scale, bool split);
    void      draw_whole_contents(float scale);
    void      draw_secondary_contents(float scale);
    void      draw_section_label(const std::string& text) const;

    Phase  m_phase{ Phase::Whole };
    Side   m_side{ Side::Left };
    double m_phase_start{ 0.0 };   // time (s) the current phase began
    double m_hold_start{ -1.0 };   // time (s) the grip was pressed, -1 when not held
    float  m_hold_progress{ 0.f }; // 0..1 while holding
    double m_dock_anim_start{ -1.0 };
    float  m_dock_from_x{ 0.f };   // panel x when a dock animation began
    float  m_shake_x{ 0.f };
    float  m_shake_y{ 0.f };
    bool   m_animating{ false };
};

} // namespace Slyce
} } // namespace Slic3r::GUI
