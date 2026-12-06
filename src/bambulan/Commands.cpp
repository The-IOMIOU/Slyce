// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Commands.hpp"

#include <nlohmann/json.hpp>

#include <optional>
#include <sstream>
#include <exception>
#include <type_traits>
#include <string>

namespace BambuLan {

namespace {

using nlohmann::json;

std::string simple_print_command(Sequence &seq, const char *command)
{
    json j;
    j["print"] = { { "sequence_id", seq.next() }, { "command", command }, { "param", "" } };
    return j.dump();
}

template<class T> void take(const json &j, const char *key, std::optional<T> &out)
{
    auto it = j.find(key);
    if (it == j.end() || it->is_null())
        return;
    try {
        if constexpr (std::is_same_v<T, std::string>) {
            out = it->is_string() ? it->get<std::string>() : it->dump();
        } else if (it->is_string()) {
            // Some fields arrive as numbers in strings.
            out = T(std::stod(it->get<std::string>()));
        } else if (it->is_number()) {
            out = it->get<T>();
        }
    } catch (const std::exception &) {
    }
}

} // namespace

std::string cmd_pushall(Sequence &seq)
{
    json j;
    j["pushing"] = { { "sequence_id", seq.next() }, { "command", "pushall" }, { "version", 1 }, { "push_target", 1 } };
    return j.dump();
}

std::string cmd_pause(Sequence &seq) { return simple_print_command(seq, "pause"); }
std::string cmd_resume(Sequence &seq) { return simple_print_command(seq, "resume"); }
std::string cmd_stop(Sequence &seq) { return simple_print_command(seq, "stop"); }

std::string cmd_chamber_light(Sequence &seq, bool on)
{
    // The flashing fields are ignored for on/off but must be present.
    json j;
    j["system"] = { { "sequence_id", seq.next() }, { "command", "ledctrl" }, { "led_node", "chamber_light" },
                    { "led_mode", on ? "on" : "off" }, { "led_on_time", 500 }, { "led_off_time", 500 },
                    { "loop_times", 1 }, { "interval_time", 1000 } };
    return j.dump();
}

std::string cmd_project_file(Sequence &seq, const ProjectFileParams &p)
{
    json j;
    j["print"] = {
        { "sequence_id", seq.next() },
        { "command", "project_file" },
        { "param", "Metadata/plate_" + std::to_string(p.plate) + ".gcode" },
        { "project_id", "0" },
        { "profile_id", "0" },
        { "task_id", "0" },
        { "subtask_id", "0" },
        { "subtask_name", p.task_name.empty() ? p.file_name : p.task_name },
        { "file", "" },
        { "url", "ftp:///" + p.file_name },
        { "md5", "" },
        { "timelapse", p.timelapse },
        { "bed_type", "auto" },
        { "bed_levelling", p.bed_levelling },
        { "flow_cali", p.flow_cali },
        { "vibration_cali", p.vibration_cali },
        { "layer_inspect", p.layer_inspect },
        { "use_ams", p.use_ams },
        { "ams_mapping", p.ams_mapping },
    };
    if (p.use_ams && ! p.ams_mapping.empty()) {
        json mapping = json::parse(p.ams_mapping, nullptr, false);
        if (! mapping.is_discarded())
            j["print"]["ams_mapping"] = mapping;
    }
    return j.dump();
}

bool Status::merge_report(const std::string &text)
{
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || ! j.is_object())
        return false;
    auto sys = j.find("system");
    if (sys != j.end() && sys->is_object()) {
        take(*sys, "command", command);
        take(*sys, "result", result);
        take(*sys, "reason", reason);
        return true;
    }
    auto it = j.find("print");
    if (it == j.end() || ! it->is_object())
        return false;
    const json &p = *it;
    take(p, "gcode_state", gcode_state);
    take(p, "mc_percent", percent);
    take(p, "mc_remaining_time", remaining_min);
    take(p, "layer_num", layer);
    take(p, "total_layer_num", total_layers);
    take(p, "nozzle_temper", nozzle_temp);
    take(p, "nozzle_target_temper", nozzle_target);
    take(p, "bed_temper", bed_temp);
    take(p, "bed_target_temper", bed_target);
    take(p, "subtask_name", task_name);
    take(p, "print_error", print_error);
    take(p, "command", command);
    take(p, "result", result);
    take(p, "reason", reason);
    return true;
}

std::string Status::summary() const
{
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(0);
    s << "state " << gcode_state.value_or("?");
    if (task_name && ! task_name->empty())
        s << " | " << *task_name;
    if (percent)
        s << " | " << *percent << "%";
    if (layer && total_layers)
        s << " | layer " << *layer << "/" << *total_layers;
    if (remaining_min)
        s << " | " << *remaining_min << " min left";
    s.precision(1);
    if (nozzle_temp)
        s << " | nozzle " << *nozzle_temp << "/" << nozzle_target.value_or(0) << " C";
    if (bed_temp)
        s << " | bed " << *bed_temp << "/" << bed_target.value_or(0) << " C";
    if (print_error && *print_error != 0)
        s << " | error " << *print_error;
    return s.str();
}

} // namespace BambuLan
