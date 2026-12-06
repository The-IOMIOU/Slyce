// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
//
// Gears and gearboxes (decision 0023): a pair from tooth counts or from a ratio and a centre distance, or a
// whole gearbox with its enclosure, added to the plate, with the torque estimate. A plain wx window so the
// engine can be tried now; Duo 2 owns the final panels.
#pragma once

#include <optional>
#include <vector>

#include <wx/dialog.h>

#include "libslic3r/Gearbox.hpp"
#include "libslic3r/Gears.hpp"

class wxButton;
class wxChoice;
class wxListBox;
class wxRadioButton;
class wxSpinCtrl;
class wxSpinCtrlDouble;
class wxTextCtrl;
class wxWindow;

namespace Slic3r { namespace GUI { namespace Slyce {

class GearDialog : public wxDialog
{
public:
    // Opens the window, or brings the open one to the front.
    static void show(wxWindow *parent);

private:
    explicit GearDialog(wxWindow *parent);
    ~GearDialog() override;

    wxWindow *build_pair_page(wxWindow *parent);
    wxWindow *build_box_page(wxWindow *parent);

    Gears::GearSpec       pair_spec() const;
    Gears::GearboxRequest box_request() const;

    void calculate_pair();
    void show_pair(int index);
    void add_pair();
    void calculate_box();
    void add_box();

    // Gear pair page
    wxRadioButton    *m_by_teeth      = nullptr;
    wxRadioButton    *m_by_ratio      = nullptr;
    wxSpinCtrl       *m_z1            = nullptr;
    wxSpinCtrl       *m_z2            = nullptr;
    wxSpinCtrlDouble *m_ratio         = nullptr;
    wxSpinCtrlDouble *m_center        = nullptr;
    wxSpinCtrlDouble *m_module        = nullptr;
    wxSpinCtrlDouble *m_face          = nullptr;
    wxChoice         *m_style         = nullptr;
    wxSpinCtrlDouble *m_helix         = nullptr;
    wxSpinCtrlDouble *m_backlash      = nullptr;
    wxChoice         *m_bore          = nullptr;
    wxSpinCtrlDouble *m_shaft         = nullptr;
    wxSpinCtrlDouble *m_fit           = nullptr;
    wxSpinCtrl       *m_ribs          = nullptr;
    wxSpinCtrlDouble *m_pair_strength = nullptr;
    wxListBox        *m_options       = nullptr;
    wxTextCtrl       *m_pair_text     = nullptr;
    wxButton         *m_add_pair      = nullptr;
    std::vector<Gears::GearPair> m_pairs;

    // Gearbox page
    wxSpinCtrlDouble *m_box_ratio      = nullptr;
    wxSpinCtrlDouble *m_box_module     = nullptr;
    wxSpinCtrlDouble *m_box_face       = nullptr;
    wxSpinCtrlDouble *m_box_stage      = nullptr;
    wxChoice         *m_box_style      = nullptr;
    wxSpinCtrlDouble *m_motor_shaft    = nullptr;
    wxSpinCtrl       *m_motor_ribs     = nullptr;
    wxSpinCtrlDouble *m_output_shaft   = nullptr;
    wxSpinCtrlDouble *m_grid           = nullptr;
    wxSpinCtrlDouble *m_stall          = nullptr;
    wxSpinCtrlDouble *m_rpm            = nullptr;
    wxSpinCtrlDouble *m_efficiency     = nullptr;
    wxSpinCtrlDouble *m_box_strength   = nullptr;
    wxTextCtrl       *m_box_text       = nullptr;
    wxButton         *m_add_box        = nullptr;
    std::optional<Gears::GearboxDesign> m_box;
};

} } } // namespace Slic3r::GUI::Slyce
