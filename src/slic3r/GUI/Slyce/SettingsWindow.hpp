// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include <wx/string.h>
#include <wx/timer.h>

#include "libslic3r/PrintConfig.hpp"
#include "slic3r/GUI/GUI_Utils.hpp"

class wxScrolledWindow;
class wxSizer;
class wxStaticText;
class wxWindow;
class TextInput;
class ComboBox;
class CheckBox;

namespace Slic3r { namespace GUI {

class ConfigOptionsGroup;

namespace Slyce {

class ChipRow;
class InfillTiles;
class TabList;

// The Slyce settings window (docs/ui, Settings.dc.html): the process settings grouped in eight tabs
// (Quality, Strength, Speed, Support, Adhesion, Styles, Multimaterial, Others), with search, the
// Simple / Advanced / Expert modes, a Global or per-object scope and a dot on every value that differs
// from the system preset (Global) or is overridden for the object.
//
// Each row is an Orca field built from the setting's definition (ConfigOptionsGroup), so types, limits,
// units and tooltips come from PrintConfig. A change is written the way the Process tab or the object list
// writes it, so presets turn dirty and the plate reslices as usual. The Strength tab shows the engine's
// sparse infill patterns as tiles; the Quality tab has layer-height presets that keep the shells' thickness.
//
// One modeless window, opened from the floating menu while the Slyce look is on.
class SettingsWindow : public DPIDialog
{
public:
    // Opens the window, on `tab` if given ("Quality", "Strength", ...), or brings it to the front.
    static void open(const std::string& tab = {});

    ~SettingsWindow() override;

protected:
    void on_dpi_changed(const wxRect& suggested_rect) override;

private:
    enum class Mode { Simple, Advanced, Expert };

    explicit SettingsWindow(wxWindow* parent);

    void select_tab(size_t idx);
    void schedule_refresh();
    void refresh();
    void load_config();
    void build_content();
    void build_search_results(wxSizer* sizer);
    void build_quality_presets(wxSizer* sizer);
    void build_infill_tiles(wxSizer* sizer);
    void add_group(wxSizer* sizer, const wxString& title, const std::vector<std::string>& keys);
    void update_tab_counts();
    void paint_slyce(wxWindow* root);

    bool key_available(const std::string& key) const;
    bool key_in_mode(const std::string& key) const;
    bool is_changed(const std::string& key) const;
    std::string first_filament() const;

    void on_value_changed(const std::string& key);
    void apply_values(DynamicPrintConfig values);

    size_t             m_tab { 0 };
    Mode               m_mode { Mode::Advanced };
    int                m_scope { -1 }; // -1: Global, otherwise the index of a model object
    wxString           m_search;
    DynamicPrintConfig m_config;       // what the rows show and edit
    bool               m_refresh_pending { false };
    wxTimer            m_refresh_timer; // a refresh waits for the main event loop (see schedule_refresh)

    TabList*          m_tabs { nullptr };
    ChipRow*          m_modes { nullptr };
    ::TextInput*      m_search_ctrl { nullptr };
    ::ComboBox*       m_scope_ctrl { nullptr };
    wxScrolledWindow* m_content { nullptr };
    std::vector<std::shared_ptr<ConfigOptionsGroup>> m_groups;
};

} } } // namespace Slic3r::GUI::Slyce
