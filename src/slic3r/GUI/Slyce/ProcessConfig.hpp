// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <string>

namespace Slic3r {

class DynamicPrintConfig;

namespace GUI { namespace Slyce {

// The edited process preset, or nullptr before the app has loaded one.
const DynamicPrintConfig* process_config();

// Writes `values` into the edited process preset the way the Process tab does, so the preset turns dirty,
// Orca's own checks run (vase mode asks before it changes walls and infill) and the plate reslices.
// Runs after the current event or frame, never inside a render pass.
void set_process_values(DynamicPrintConfig values);

// Infill pattern remembered for a filament preset (Settings, "Remember for this filament"). Kept in the app
// config until filament presets have their own infill keys (decision 0017). Empty when none is remembered.
std::string remembered_infill(const std::string& filament_preset);
void        remember_infill(const std::string& filament_preset, const std::string& pattern);
void        forget_infill(const std::string& filament_preset);
// Called when the first filament changes: brings back the pattern remembered for it, if any.
void        on_first_filament_selected(const std::string& filament_preset);

} } } // namespace Slic3r::GUI::Slyce
