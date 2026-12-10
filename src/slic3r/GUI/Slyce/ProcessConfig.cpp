// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "ProcessConfig.hpp"

#include <utility>

#include "libslic3r/AppConfig.hpp"
#include "libslic3r/Config.hpp"
#include "libslic3r/Preset.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/Tab.hpp"
#include "Theme.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {
// App-config section: filament preset name -> sparse infill pattern key.
constexpr const char* INFILL_SECTION = "slyce_infill_by_filament";
} // namespace

const DynamicPrintConfig* process_config()
{
    const PresetBundle* bundle = wxGetApp().preset_bundle;
    return bundle ? &bundle->prints.get_edited_preset().config : nullptr;
}

void set_process_values(DynamicPrintConfig values)
{
    wxGetApp().CallAfter([values = std::move(values)] {
        Tab* tab = wxGetApp().get_tab(Preset::TYPE_PRINT);
        if (tab == nullptr || tab->get_config() == nullptr)
            return;
        DynamicPrintConfig conf = *tab->get_config();
        conf.apply(values);
        tab->load_config(conf);
        if (MainFrame* frame = wxGetApp().mainframe)
            frame->on_config_changed(tab->get_config());
    });
}

std::string remembered_infill(const std::string& filament_preset)
{
    const AppConfig* cfg = wxGetApp().app_config;
    return cfg != nullptr && !filament_preset.empty() ? cfg->get(INFILL_SECTION, filament_preset) : std::string();
}

void remember_infill(const std::string& filament_preset, const std::string& pattern)
{
    if (AppConfig* cfg = wxGetApp().app_config; cfg != nullptr && !filament_preset.empty())
        cfg->set(INFILL_SECTION, filament_preset, pattern);
}

void forget_infill(const std::string& filament_preset)
{
    if (AppConfig* cfg = wxGetApp().app_config; cfg != nullptr)
        cfg->erase(INFILL_SECTION, filament_preset);
}

void on_first_filament_selected(const std::string& filament_preset)
{
    if (!Theme::active())
        return;
    const std::string pattern = remembered_infill(filament_preset);
    const DynamicPrintConfig* cfg = process_config();
    if (pattern.empty() || cfg == nullptr || !cfg->has("sparse_infill_pattern"))
        return;
    if (cfg->option("sparse_infill_pattern")->serialize() == pattern)
        return;
    DynamicPrintConfig v;
    auto* opt = print_config_def.get("sparse_infill_pattern")->create_default_option();
    if (!opt->deserialize(pattern)) {
        delete opt;
        return;
    }
    v.set_key_value("sparse_infill_pattern", opt);
    set_process_values(std::move(v));
}

} } } // namespace Slic3r::GUI::Slyce
