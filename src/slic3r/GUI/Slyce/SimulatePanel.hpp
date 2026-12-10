// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <array>
#include <chrono>
#include <string>
#include <vector>

#include <wx/colour.h>
#include <wx/panel.h>
#include <wx/string.h>
#include <wx/timer.h>

class wxSizer;
class wxStaticText;
class wxWindow;
class ComboBox;

namespace Slic3r { namespace GUI { namespace Slyce {

// ---- What the Simulate page shows and edits ----
//
// The solver (decision 0004) is not built yet. The page runs on the placeholder values below; the solver
// side replaces them: SimulatePanel::set_report() with a real SimReport after a run, and
// SimulatePanel::material_for_first_filament() with a data-sheet lookup (0004, "Material data").

// Tests of decision 0004 offered in the picker. Only Pressure has options on the page so far.
enum class SimTest { StandOnIt, Drop, Pressure, Squeeze, Hinge, HotCar };

// Speed modes of decision 0004: seconds, minutes, or overnight.
enum class SimDetail { Preview, Standard, Detailed };

// A pressure emitter (decision 0004, "Pressure emitters").
struct SimEmitter
{
    enum class Form { Ball, Jet, Face, Fill };
    enum class Profile { RampUntilFailure, Pulse, Steady };
    enum class Gas { AirUnlimited, Co2Unlimited, WaterUnlimited };

    int     chamber { 1 };            // chamber the emitter fills, numbered as the solver finds them
    Form    form { Form::Fill };
    Profile profile { Profile::RampUntilFailure };
    int     ramp_psi_per_s { 5 };     // only for RampUntilFailure
    Gas     gas { Gas::AirUnlimited };
};

// The material of the first filament: its name and colour are real, its strengths are placeholders.
struct SimMaterial
{
    std::string filament;             // filament preset name
    wxColour    colour;               // the filament's own colour
    double      along_layers_mpa { 0. };  // tensile strength in the layer (X-Y)
    double      across_layers_mpa { 0. }; // tensile strength between layers (Z)
    bool        placeholder { true }; // true while the strengths are not read from the filament's data sheet
    bool        calibrated { false }; // true once the owner's own test prints calibrated it
};

// One way the part can fail, ranked by how early and how often it appears across the varied inputs.
struct SimScenario
{
    wxString what;                    // e.g. "Splits between layers at the seam"
    double   failure_psi { 0. };
    wxString how_often;               // e.g. "most runs"
};

// The failure report and safe rating of a test that ended in failure (decision 0004).
struct SimReport
{
    bool     placeholder { true };    // labelled "Illustration, not a real result" while true
    wxString title;                   // e.g. "Air chamber · pressure"
    wxString headline;                // the failure that went first, as a sentence, e.g. "Layer split at 52 psi"
    wxString location;                // e.g. "Layers 14–15, starting at the seam"
    double   failure_psi { 0. };      // worst likely case
    double   range_min_psi { 0. };    // across the ranked scenarios
    double   range_max_psi { 0. };
    double   stored_energy_j { 0. };
    double   peak_stress_mpa { 0. };
    int      deformation_scale { 20 }; // exaggeration of the shown deformation
    std::vector<SimScenario> scenarios;
    double   safety_factor { 3. };
    double   safe_short_psi { 0. };
    double   safe_sustained_psi { 0. };
    double   safe_repeated_psi { 0. };
    double   window_ms { 300. };      // length of the failure clip the timeline plays
    std::array<wxString, 3> stages;   // what happens at the start, middle and end of the clip
};

namespace sim {
class Chips;
class Viewport;
class PlayButton;
class Scrubber;
class ScenarioList;
class ColourDot;
}

// The Simulate workspace (docs/ui, Simulate.dc.html): test setup on the left, the viewport with failure
// playback in the middle, the failure report and safe rating on the right. A page of the main tab bar that
// exists only while the Slyce look is on (MainFrame::slyce_update_simulate_tab). It always uses the Slyce
// palette, whatever Orca's light or dark mode.
class SimulatePanel : public wxPanel
{
public:
    explicit SimulatePanel(wxWindow* parent);
    ~SimulatePanel() override;

    // The placeholder report the page shows until the solver gives a real one. Every number is an
    // illustration (the mockup's), not a result.
    static SimReport placeholder_report();
    // The first filament's name and colour from the preset bundle; strengths are placeholders until the
    // data-sheet table of decision 0004 exists.
    static SimMaterial material_for_first_filament();

    // Shows `report` (the solver calls this after a run) and rewinds the playback.
    void set_report(const SimReport& report);

    SimTest           test() const { return m_test; }
    SimDetail         detail() const { return m_detail; }
    const SimEmitter& emitter() const { return m_emitter; }

    // Called by MainFrame on a DPI or system colour change: the page is rebuilt at the new size.
    void msw_rescale();
    void sys_color_changed();

    void pause();

private:
    void build();
    wxWindow* build_left(wxWindow* parent);
    wxSizer*  build_centre(wxWindow* parent);
    wxWindow* build_right(wxWindow* parent);
    void update_material();
    void update_playback();
    void update_detail_note();
    void play();
    void seek(double t);
    void on_timer(wxTimerEvent& e);
    double playback_ms() const; // how long the clip takes at the chosen speed

    SimTest    m_test { SimTest::Pressure };
    SimDetail  m_detail { SimDetail::Standard };
    SimEmitter m_emitter;
    SimMaterial m_material;
    SimReport  m_report;
    int        m_scenario { 0 };   // ranked scenario shown in the viewport
    int        m_speed { 1 };      // 0: real time, 1: 10x slower, 2: 100x slower
    double     m_t { 0. };         // playback position in the clip, 0..1
    bool       m_playing { false };
    std::chrono::steady_clock::time_point m_last_tick;
    wxTimer    m_timer;

    sim::Viewport*     m_viewport { nullptr };
    sim::PlayButton*   m_play { nullptr };
    sim::Scrubber*     m_scrubber { nullptr };
    sim::ScenarioList* m_scenarios { nullptr };
    sim::ColourDot*    m_material_dot { nullptr };
    wxStaticText*      m_material_name { nullptr };
    wxStaticText*      m_detail_note { nullptr };
    ::ComboBox*        m_ramp { nullptr };
};

} } } // namespace Slic3r::GUI::Slyce
