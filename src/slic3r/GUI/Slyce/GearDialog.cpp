// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "GearDialog.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/font.h>
#include <wx/listbox.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "libslic3r/TriangleMesh.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/GUI_ObjectList.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/Plater.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

using namespace Slic3r::Gears;

namespace {

GearDialog *s_open = nullptr;

constexpr double kPi = 3.14159265358979323846;

wxSpinCtrlDouble *spin_double(wxWindow *parent, double min, double max, double value, double step, int digits)
{
    auto *ctrl = new wxSpinCtrlDouble(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(110, -1), wxSP_ARROW_KEYS, min, max,
                                      value, step);
    ctrl->SetDigits(digits);
    return ctrl;
}

wxSpinCtrl *spin_int(wxWindow *parent, int min, int max, int value)
{
    return new wxSpinCtrl(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(110, -1), wxSP_ARROW_KEYS, min, max, value);
}

// A two-column grid of "label: control" rows.
struct Rows
{
    wxWindow         *parent;
    wxFlexGridSizer  *grid;
    explicit Rows(wxWindow *p) : parent(p), grid(new wxFlexGridSizer(2, FromDIP(4, p), FromDIP(10, p))) { grid->AddGrowableCol(1); }
    static int FromDIP(int v, wxWindow *w) { return w->FromDIP(v); }
    template<class T> T *add(const wxString &label, T *ctrl, const wxString &tip = wxEmptyString)
    {
        auto *text = new wxStaticText(parent, wxID_ANY, label);
        grid->Add(text, 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(ctrl, 0, wxEXPAND);
        if (!tip.empty()) {
            text->SetToolTip(tip);
            ctrl->SetToolTip(tip);
        }
        return ctrl;
    }
};

wxChoice *style_choice(wxWindow *parent)
{
    wxArrayString styles;
    styles.Add(_L("Spur (straight teeth)"));
    styles.Add(_L("Helical"));
    styles.Add(_L("Herringbone"));
    auto *choice = new wxChoice(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, styles);
    choice->SetSelection(2);
    return choice;
}

GearStyle style_from(const wxChoice *choice)
{
    switch (choice->GetSelection()) {
    case 0: return GearStyle::Spur;
    case 1: return GearStyle::Helical;
    default: return GearStyle::Herringbone;
    }
}

wxTextCtrl *report_box(wxWindow *parent)
{
    auto *text = new wxTextCtrl(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(parent->FromDIP(420), parent->FromDIP(260)),
                                wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
    text->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
    return text;
}

void add_mesh(const indexed_triangle_set &its, const wxString &name)
{
    if (its.indices.empty())
        return;
    wxGetApp().obj_list()->load_mesh_object(TriangleMesh(its), name);
}

wxString problem_text(GearboxProblem problem)
{
    switch (problem) {
    case GearboxProblem::BadRequest: return _L("The values are out of range. Check the ratio, module and face width.");
    case GearboxProblem::NoTeethCombination: return _L("No tooth counts give this ratio within the limits. Try a different ratio or a larger stage ratio.");
    case GearboxProblem::NoLayout: return _L("The gears could not be placed without hitting each other's shafts. Try a smaller module or no grid.");
    case GearboxProblem::ShaftTooBigForPinion:
        return _L("The shaft is too thick for the smallest gear. Use a larger module or a thinner shaft.");
    default: return wxEmptyString;
    }
}

} // namespace

void GearDialog::show(wxWindow *parent)
{
    if (s_open == nullptr)
        s_open = new GearDialog(parent);
    s_open->Show();
    s_open->Raise();
}

GearDialog::~GearDialog()
{
    if (s_open == this)
        s_open = nullptr;
}

GearDialog::GearDialog(wxWindow *parent)
    : wxDialog(parent, wxID_ANY, _L("Gears and gearboxes"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    auto *book = new wxNotebook(this, wxID_ANY);
    book->AddPage(build_pair_page(book), _L("Gear pair"));
    book->AddPage(build_box_page(book), _L("Gearbox"));

    auto *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(book, 1, wxEXPAND | wxALL, FromDIP(8));
    auto *close = new wxButton(this, wxID_CLOSE, _L("Close"));
    close->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Close(); });
    sizer->Add(close, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) { Destroy(); });

    SetSizerAndFit(sizer);
    wxGetApp().UpdateDlgDarkUI(this);
    CenterOnParent();

    calculate_pair();
    calculate_box();
}

// ---- Gear pair -------------------------------------------------------------------------------------------------

wxWindow *GearDialog::build_pair_page(wxWindow *parent)
{
    auto *page = new wxPanel(parent);
    auto *left = new wxBoxSizer(wxVERTICAL);

    m_by_teeth = new wxRadioButton(page, wxID_ANY, _L("I choose the tooth counts"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
    m_by_ratio = new wxRadioButton(page, wxID_ANY, _L("I give a ratio and the distance between the centres"));
    left->Add(m_by_teeth, 0, wxBOTTOM, FromDIP(2));
    left->Add(m_by_ratio, 0, wxBOTTOM, FromDIP(8));

    Rows rows(page);
    m_z1     = rows.add(_L("Driving gear teeth"), spin_int(page, 6, 300, 12));
    m_z2     = rows.add(_L("Driven gear teeth"), spin_int(page, 6, 300, 36));
    m_ratio  = rows.add(_L("Ratio (driven turns once per N turns)"), spin_double(page, 0.1, 20, 3, 0.1, 2));
    m_center = rows.add(_L("Centre distance (mm)"), spin_double(page, 3, 500, 30, 0.5, 2),
                        _L("Distance between the two shafts. The gears are made to mesh exactly at this distance."));
    m_module = rows.add(_L("Module (tooth size, mm)"), spin_double(page, 0.3, 10, 1, 0.05, 2),
                        _L("Pitch diameter divided by the tooth count. 1 mm prints well with a 0.4 mm nozzle; bigger teeth are stronger."));
    m_face     = rows.add(_L("Thickness (mm)"), spin_double(page, 1, 100, 6, 0.5, 1));
    m_style    = rows.add(_L("Teeth"), style_choice(page),
                          _L("Herringbone gears centre themselves along the shaft and run quieter. Spur gears are simplest."));
    m_helix    = rows.add(_L("Helix angle (°)"), spin_double(page, 0, 45, 20, 1, 0));
    m_backlash = rows.add(_L("Backlash per gear (mm)"), spin_double(page, 0, 1, 0.15, 0.01, 2),
                          _L("Each tooth is thinned by this much so printed gears don't bind. 0.1–0.2 mm suits most printers."));
    wxArrayString bores;
    bores.Add(_L("None"));
    bores.Add(_L("Round"));
    bores.Add(_L("D-flat"));
    bores.Add(_L("Cross axle"));
    m_bore = rows.add(_L("Shaft hole"), new wxChoice(page, wxID_ANY, wxDefaultPosition, wxDefaultSize, bores));
    m_bore->SetSelection(1);
    m_shaft = rows.add(_L("Shaft diameter (mm)"), spin_double(page, 0.5, 50, 3, 0.05, 2));
    m_fit   = rows.add(_L("Fit clearance (mm)"), spin_double(page, -0.3, 1, 0.1, 0.01, 2),
                       _L("Added to the hole's diameter. 0.1 mm is a press fit, 0.3 mm turns freely."));
    m_ribs  = rows.add(_L("Crush ribs"), spin_int(page, 0, 12, 0),
                       _L("Small ribs inside the hole that the shaft squeezes flat, so a press fit forgives small size errors."));
    m_pair_strength = rows.add(_L("Filament bending strength (MPa)"), spin_double(page, 5, 300, 65, 1, 0),
                               _L("From the filament's data sheet, X-Y direction. Bambu PLA Tough+: 65 MPa, PLA Basic: 76 MPa."));
    left->Add(rows.grid, 0, wxEXPAND);

    auto *right = new wxBoxSizer(wxVERTICAL);
    right->Add(new wxStaticText(page, wxID_ANY, _L("Options that fit (best first)")), 0, wxBOTTOM, FromDIP(2));
    m_options = new wxListBox(page, wxID_ANY, wxDefaultPosition, wxSize(FromDIP(420), FromDIP(110)));
    right->Add(m_options, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
    m_pair_text = report_box(page);
    right->Add(m_pair_text, 1, wxEXPAND | wxBOTTOM, FromDIP(6));
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    auto *calc  = new wxButton(page, wxID_ANY, _L("Calculate"));
    m_add_pair  = new wxButton(page, wxID_ANY, _L("Add to plate"));
    buttons->Add(calc, 0, wxRIGHT, FromDIP(6));
    buttons->Add(m_add_pair);
    right->Add(buttons, 0, wxALIGN_RIGHT);

    auto *sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(left, 0, wxALL, FromDIP(8));
    sizer->Add(right, 1, wxEXPAND | wxALL, FromDIP(8));
    page->SetSizer(sizer);

    auto mode_changed = [this](wxCommandEvent &) {
        const bool teeth = m_by_teeth->GetValue();
        m_z1->Enable(teeth);
        m_z2->Enable(teeth);
        m_ratio->Enable(!teeth);
        m_center->Enable(!teeth);
        calculate_pair();
    };
    m_by_teeth->Bind(wxEVT_RADIOBUTTON, mode_changed);
    m_by_ratio->Bind(wxEVT_RADIOBUTTON, mode_changed);
    m_ratio->Enable(false);
    m_center->Enable(false);
    calc->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { calculate_pair(); });
    m_options->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) { show_pair(m_options->GetSelection()); });
    m_add_pair->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { add_pair(); });
    return page;
}

GearSpec GearDialog::pair_spec() const
{
    GearSpec spec;
    spec.module          = m_module->GetValue();
    spec.face_width      = m_face->GetValue();
    spec.style           = style_from(m_style);
    spec.helix_angle_deg = m_helix->GetValue();
    spec.backlash        = m_backlash->GetValue();
    spec.bore.type       = BoreType(m_bore->GetSelection());
    spec.bore.shaft_diameter = m_shaft->GetValue();
    spec.bore.fit_clearance  = m_fit->GetValue();
    spec.bore.crush_ribs     = m_ribs->GetValue();
    return spec;
}

void GearDialog::calculate_pair()
{
    m_pairs.clear();
    m_options->Clear();
    const GearSpec spec = pair_spec();
    if (m_by_teeth->GetValue()) {
        GearSpec pinion = spec, gear = spec;
        pinion.teeth = m_z1->GetValue();
        gear.teeth   = m_z2->GetValue();
        if (std::optional<GearPair> pair = make_pair(pinion, gear))
            m_pairs.push_back(*pair);
    } else {
        PairRequest request;
        request.ratio  = m_ratio->GetValue();
        request.center = m_center->GetValue();
        request.base   = spec;
        m_pairs = pairs_for_ratio_and_center(request, 10);
    }
    for (const GearPair &pair : m_pairs)
        // TRN: one gear pair option: tooth counts, module, ratio and centre distance
        m_options->Append(wxString::Format(_L("%d : %d teeth, module %.2f, ratio %.3f, centres %.2f mm"), pair.pinion.teeth,
                                           pair.gear.teeth, pair.pinion.module, pair.ratio(), pair.center_distance));
    m_add_pair->Enable(!m_pairs.empty());
    if (m_pairs.empty()) {
        m_pair_text->SetValue(m_by_teeth->GetValue() ?
                                  _L("These gears don't mesh well (too few teeth for the overlap, or the teeth would undercut).") :
                                  _L("No pair fits this ratio and distance. Try another distance or ratio."));
        return;
    }
    m_options->SetSelection(0);
    show_pair(0);
}

void GearDialog::show_pair(int index)
{
    if (index < 0 || index >= int(m_pairs.size()))
        return;
    const GearPair &pair    = m_pairs[index];
    const double    sigma   = m_pair_strength->GetValue();
    const GearRadii rp      = gear_radii(pair.pinion);
    const GearRadii rg      = gear_radii(pair.gear);
    const double    y_p     = lewis_form_factor(pair.pinion);
    const double    y_g     = lewis_form_factor(pair.gear);
    const double    force   = std::min(tooth_break_force(pair.pinion, sigma), tooth_break_force(pair.gear, sigma));
    // Torque on each shaft when that tooth force acts at the working pitch radius.
    const double    rw_p    = pair.center_distance * pair.pinion.teeth / double(pair.pinion.teeth + pair.gear.teeth);
    const double    rw_g    = pair.center_distance - rw_p;

    wxString text;
    text << wxString::Format(_L("Ratio: %.3f : 1"), pair.ratio()) << "\n";
    text << wxString::Format(_L("Centre distance: %.3f mm"), pair.center_distance) << "\n";
    text << wxString::Format(_L("Contact ratio: %.2f (above 1.1 runs smoothly)"), pair.contact_ratio) << "\n";
    text << wxString::Format(_L("Pressure angle in mesh: %.1f°"), pair.working_pressure_angle * 180. / kPi) << "\n\n";
    text << wxString::Format(_L("Driving gear: %d teeth, outside diameter %.2f mm, profile shift %.3f"), pair.pinion.teeth,
                             2. * rp.tip, pair.pinion.profile_shift)
         << "\n";
    text << wxString::Format(_L("Driven gear: %d teeth, outside diameter %.2f mm, profile shift %.3f"), pair.gear.teeth, 2. * rg.tip,
                             pair.gear.profile_shift)
         << "\n\n";
    text << _L("Strength (short loads)") << "\n";
    text << wxString::Format(_L("Lewis form factor: driving %.3f, driven %.3f"), y_p, y_g) << "\n";
    text << wxString::Format(_L("A tooth may break at a tooth force of about %.0f N:"), force) << "\n";
    text << wxString::Format(_L("  %.3f N·m on the driving shaft, %.3f N·m on the driven shaft."), force * rw_p / 1000.,
                             force * rw_g / 1000.)
         << "\n";
    text << _L("PLA gears that run for long tend to fail by heat first.") << "\n";
    m_pair_text->SetValue(text);
}

void GearDialog::add_pair()
{
    const int index = m_options->GetSelection();
    if (index < 0 || index >= int(m_pairs.size()))
        return;
    const GearPair &pair = m_pairs[index];
    Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Add gears"));
    add_mesh(gear_mesh(pair.pinion), wxString::Format(_L("Gear %d teeth"), pair.pinion.teeth));
    add_mesh(gear_mesh(pair.gear), wxString::Format(_L("Gear %d teeth"), pair.gear.teeth));
    wxGetApp().mainframe->update_title();
}

// ---- Gearbox ---------------------------------------------------------------------------------------------------

wxWindow *GearDialog::build_box_page(wxWindow *parent)
{
    auto *page = new wxPanel(parent);
    Rows  rows(page);
    m_box_ratio  = rows.add(_L("Ratio (output turns once per N motor turns)"), spin_double(page, 1.1, 2000, 10, 0.5, 2));
    m_box_module = rows.add(_L("Module (tooth size, mm)"), spin_double(page, 0.5, 5, 1, 0.05, 2));
    m_box_face   = rows.add(_L("Gear thickness (mm)"), spin_double(page, 2, 40, 6, 0.5, 1));
    m_box_stage  = rows.add(_L("Most ratio per stage"), spin_double(page, 1.5, 8, 5, 0.5, 1),
                            _L("Higher packs more reduction into each pair of gears, so fewer stages but bigger gears."));
    m_box_style  = rows.add(_L("Teeth"), style_choice(page));
    m_motor_shaft = rows.add(_L("Motor shaft diameter (mm)"), spin_double(page, 0.5, 12, 2, 0.05, 2),
                             _L("The motor gear is a press fit on a smooth shaft."));
    m_motor_ribs  = rows.add(_L("Crush ribs on the motor gear"), spin_int(page, 0, 12, 3));
    m_output_shaft = rows.add(_L("Shaft diameter (mm)"), spin_double(page, 1, 12, 3, 0.05, 2),
                              _L("Middle shafts and the output shaft, e.g. 3 mm steel pins or filament."));
    m_grid = rows.add(_L("Snap shafts to a grid (mm)"), spin_double(page, 0, 50, 0, 0.5, 1),
                      _L("0 = free placement. 8 mm lines the shafts up with LEGO Technic holes."));
    m_stall = rows.add(_L("Motor stall torque (N·m)"), spin_double(page, 0.0001, 10, 0.05, 0.001, 4),
                       _L("From the motor's data sheet, or measured. 1 N·m = 10.2 kg·cm."));
    m_rpm   = rows.add(_L("Motor speed without load (rpm)"), spin_double(page, 1, 100000, 300, 10, 0));
    m_efficiency = rows.add(_L("Efficiency per stage (%)"), spin_double(page, 30, 100, 90, 1, 0),
                            _L("90% is a Slyce default for printed gears, not a measured value."));
    m_box_strength = rows.add(_L("Filament bending strength (MPa)"), spin_double(page, 5, 300, 65, 1, 0));

    auto *right = new wxBoxSizer(wxVERTICAL);
    right->Add(new wxStaticText(page, wxID_ANY, _L("Torque estimate")), 0, wxBOTTOM, FromDIP(2));
    m_box_text = report_box(page);
    right->Add(m_box_text, 1, wxEXPAND | wxBOTTOM, FromDIP(6));
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    auto *calc    = new wxButton(page, wxID_ANY, _L("Calculate"));
    m_add_box     = new wxButton(page, wxID_ANY, _L("Add to plate"));
    buttons->Add(calc, 0, wxRIGHT, FromDIP(6));
    buttons->Add(m_add_box);
    right->Add(buttons, 0, wxALIGN_RIGHT);

    auto *sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(rows.grid, 0, wxALL, FromDIP(8));
    sizer->Add(right, 1, wxEXPAND | wxALL, FromDIP(8));
    page->SetSizer(sizer);

    calc->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { calculate_box(); });
    m_add_box->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { add_box(); });
    return page;
}

GearboxRequest GearDialog::box_request() const
{
    GearboxRequest request;
    request.ratio                     = m_box_ratio->GetValue();
    request.module                    = m_box_module->GetValue();
    request.face_width                = m_box_face->GetValue();
    request.max_stage_ratio           = m_box_stage->GetValue();
    request.style                     = style_from(m_box_style);
    request.motor_bore.type           = BoreType::Round;
    request.motor_bore.shaft_diameter = m_motor_shaft->GetValue();
    request.motor_bore.fit_clearance  = request.fit_press;
    request.motor_bore.crush_ribs     = m_motor_ribs->GetValue();
    request.shaft_diameter            = m_output_shaft->GetValue();
    request.grid                      = m_grid->GetValue();
    request.motor.stall_torque_nm     = m_stall->GetValue();
    request.motor.no_load_rpm         = m_rpm->GetValue();
    request.efficiency_per_stage      = m_efficiency->GetValue() / 100.;
    request.bending_strength_mpa      = m_box_strength->GetValue();
    return request;
}

void GearDialog::calculate_box()
{
    wxBusyCursor busy;
    m_box = design_gearbox(box_request());
    m_add_box->Enable(m_box->ok());
    if (!m_box->ok()) {
        m_box_text->SetValue(problem_text(m_box->problem));
        return;
    }
    const GearboxDesign &box = *m_box;
    const TorqueReport  &t   = box.torque;
    wxString text;
    text << wxString::Format(_L("Ratio: %.3f : 1 (asked %.3f)"), box.ratio, m_box_ratio->GetValue()) << "\n";
    for (size_t i = 0; i < box.stages.size(); ++i) {
        const GearPair &pair = box.stages[i].pair;
        // TRN: one stage of a gearbox: stage number, tooth counts, module and centre distance
        text << wxString::Format(_L("Stage %d: %d → %d teeth, module %.2f, centres %.2f mm"), int(i + 1), pair.pinion.teeth,
                                 pair.gear.teeth, pair.pinion.module, pair.center_distance)
             << "\n";
    }
    const Vec2d inner = box.inner.size();
    text << wxString::Format(_L("Inside of the box: %.1f × %.1f × %.1f mm"), inner.x(), inner.y(), box.inner_height) << "\n\n";
    text << wxString::Format(_L("Output speed without load: %.1f rpm"), t.output_no_load_rpm) << "\n";
    text << wxString::Format(_L("Output torque with the motor stalled: %.3f N·m"), t.output_stall_torque_nm) << "\n";
    text << wxString::Format(_L("At peak power: %.3f N·m at %.1f rpm (%.2f W)"), t.output_peak_power_torque_nm, t.output_peak_power_rpm,
                             t.output_peak_power_w)
         << "\n";
    text << wxString::Format(_L("Gear train efficiency: %.0f%%"), t.efficiency * 100.) << "\n\n";
    text << wxString::Format(_L("Teeth may break at about %.3f N·m on the output (stage %d is the weakest)."), t.break_output_torque_nm,
                             t.weakest_stage + 1)
         << "\n";
    text << wxString::Format(_L("Safety factor against a stalled motor: %.2f"), t.safety_factor) << "\n";
    if (t.safety_factor < 1.)
        text << _L("Below 1: a stalled motor can break a tooth. Use a larger module, thicker gears or a stronger filament.") << "\n";
    text << "\n" << _L("Short loads only: PLA gears that run for long tend to fail by heat first.") << "\n";
    m_box_text->SetValue(text);
}

void GearDialog::add_box()
{
    if (!m_box || !m_box->ok())
        return;
    Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Add gearbox"));
    for (const GearboxPart &part : m_box->parts) {
        wxString name;
        switch (part.kind) {
        case GearboxPart::Kind::MotorPinion: name = _L("Gearbox motor gear"); break;
        case GearboxPart::Kind::CompoundGear: name = wxString::Format(_L("Gearbox gear on shaft %d"), part.shaft); break;
        case GearboxPart::Kind::OutputGear: name = _L("Gearbox output gear"); break;
        case GearboxPart::Kind::Spacer: name = wxString::Format(_L("Gearbox spacer on shaft %d"), part.shaft); break;
        case GearboxPart::Kind::Base: name = _L("Gearbox base"); break;
        case GearboxPart::Kind::Lid: name = _L("Gearbox lid"); break;
        }
        add_mesh(part.mesh, name);
    }
    wxGetApp().mainframe->update_title();
}

} } } // namespace Slic3r::GUI::Slyce
