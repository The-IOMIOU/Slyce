// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <array>
#include <string>

namespace Slic3r { namespace GUI {

class GLCanvas3D;

namespace Slyce {

// Prototype of the single floating menu that replaces the fixed sidebar and the tab strip (docs/ui,
// decision 0100). It is drawn with ImGui inside the 3D canvas, because wx child windows do not stack
// reliably over the GL canvas on GTK and Wayland. One menu is shared by the Prepare and Preview canvases.
//
// The header drags the panel anywhere; dropped near the left or right edge it snaps there. Holding the
// middle of the top edge splits the menu in two with a blade cut and a short screen shake; each panel can
// then be dragged on its own, and "join" merges them again. The layout is kept in the app config.
class FloatingMenu
{
public:
    // App-config key of the Preferences switch. Off by default, and off leaves the canvas unchanged.
    static constexpr const char* CONFIG_KEY = "slyce_floating_menu";
    // App-config key of the panels' docks, positions and split state.
    static constexpr const char* LAYOUT_KEY = "slyce_floating_menu_layout";
    static bool enabled();
    static FloatingMenu& instance();

    // Called inside the canvas's ImGui frame (between new_frame and end_frame).
    void render(GLCanvas3D& canvas);

    // Screen-shake offset in physical pixels, y pointing down. Zero when not shaking.
    float shake_x() const { return m_shake_x; }
    float shake_y() const { return m_shake_y; }
    bool  is_shaking() const { return m_shake_x != 0.f || m_shake_y != 0.f; }
    // True while a hold, cut, snap or slide animation needs further frames.
    bool  is_animating() const { return m_animating; }
    // Physical pixels a canvas widget at the left edge spanning rows [y0, y1] must move right so it does not
    // cover a panel there (view cube and camera buttons, Preview's plate list). 0 when no panel is in the way.
    // Uses the panels as drawn in the last frame.
    float left_inset(float y0, float y1) const;
    float bottom_left_inset(float canvas_height) const { return left_inset(canvas_height - 200.f * m_drawn_scale, canvas_height); }

private:
    enum class Phase { Whole, Cutting, Split };
    enum class Dock { Left, Right, Free };

    struct Rect { float x, y, w, h; };

    struct Panel
    {
        Dock   dock{ Dock::Left };
        float  fx{ 0.f }, fy{ 0.f };   // free position, DIP from the canvas's top-left corner
        float  content_h{ 0.f };       // height of the contents last frame, physical pixels
        double docked_at{ 0.0 };       // orders two panels docked on the same side: the first sits at the edge
        double anim_start{ -1.0 };     // a snap or slide animation from anim_from, -1 when none
        Rect   anim_from{ 0.f, 0.f, 0.f, 0.f };
    };

    void load_layout();
    void save_layout() const;
    void update_timeline(double now);
    Rect target_rect(int idx, float cw, float ch, float scale) const;
    Rect current_rect(int idx, float cw, float ch, float scale, double now) const;
    void begin_panel(const char* name, const Rect& r, float scale);
    // Returns true when the grip was clicked (used for "join").
    bool draw_grip(const char* id, const Rect& r, float scale, bool split);
    void draw_header(int idx, const Rect& r, float cw, float ch, float scale, double now);
    void draw_tabs(float scale);
    void draw_main_contents(float scale);
    void draw_secondary_contents(float scale);
    void draw_slice_row(const Rect& r, float scale, bool at_bottom);
    void draw_section_label(const std::string& text) const;
    void snap(int idx, const Rect& dropped, float cw, float scale, double now);

    std::array<Rect, 2>  m_drawn{};      // panels as drawn last frame
    int                  m_drawn_count{ 0 };
    float                m_drawn_scale{ 1.f };
    std::array<Panel, 2> m_panels;
    Phase  m_phase{ Phase::Whole };
    bool   m_loaded{ false };
    int    m_dragging{ -1 };       // panel being dragged by its header, -1 when none
    double m_phase_start{ 0.0 };   // time (s) the current phase began
    double m_hold_start{ -1.0 };   // time (s) the grip was pressed, -1 when not held
    float  m_hold_progress{ 0.f }; // 0..1 while holding
    float  m_shake_x{ 0.f };
    float  m_shake_y{ 0.f };
    bool   m_animating{ false };
    std::string m_drag_tab;        // id of the tab chip being dragged out of the menu, empty when none
    bool        m_more_open { false }; // the "..." list under the tab row
};

} // namespace Slyce
} } // namespace Slic3r::GUI
