// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// JSON messages for a Bambu printer's local MQTT channel (decision record 0005), and a summary of the
// status it reports. Implemented from the protocol notes in OpenBambuAPI (mqtt.md).

#include <cstdint>
#include <optional>
#include <string>

namespace BambuLan {

inline std::string report_topic(const std::string &serial) { return "device/" + serial + "/report"; }
inline std::string request_topic(const std::string &serial) { return "device/" + serial + "/request"; }

// Numbers each command; the printer echoes sequence_id in its reply.
class Sequence
{
public:
    std::string next() { return std::to_string(m_next++); }

private:
    uint64_t m_next { 1 };
};

std::string cmd_pushall(Sequence &seq);
std::string cmd_pause(Sequence &seq);
std::string cmd_resume(Sequence &seq);
std::string cmd_stop(Sequence &seq);
// Chamber light on or off: a harmless command for checking that the printer accepts commands.
std::string cmd_chamber_light(Sequence &seq, bool on);

struct ProjectFileParams
{
    // Name of the .gcode.3mf already uploaded to the printer's storage root.
    std::string file_name;
    int         plate { 1 };
    std::string task_name;          // shown on the printer; defaults to the file name
    bool        bed_levelling { true };
    bool        flow_cali { false };
    bool        vibration_cali { false };
    bool        timelapse { false };
    bool        layer_inspect { false };
    bool        use_ams { false };
    // JSON array text, e.g. "[0]"; required by the printer when use_ams is set.
    std::string ams_mapping;
};

// Starts printing an uploaded .gcode.3mf.
std::string cmd_project_file(Sequence &seq, const ProjectFileParams &p);

// What a print.push_status report says. P1-series printers send only changed fields, so merge
// successive reports into one Status and keep the fields not present.
struct Status
{
    std::optional<std::string> gcode_state;     // IDLE, PREPARE, RUNNING, PAUSE, FINISH, FAILED
    std::optional<int>         percent;
    std::optional<int>         remaining_min;
    std::optional<int>         layer;
    std::optional<int>         total_layers;
    std::optional<double>      nozzle_temp, nozzle_target;
    std::optional<double>      bed_temp, bed_target;
    std::optional<std::string> task_name;
    std::optional<int>         print_error;
    // The result of the last command, when the report answers one.
    std::optional<std::string> command, result, reason;

    // Reads print reports, and the command/result/reason of system replies. Returns false when the
    // message is not JSON or neither.
    bool merge_report(const std::string &json);
    std::string summary() const;
};

} // namespace BambuLan
