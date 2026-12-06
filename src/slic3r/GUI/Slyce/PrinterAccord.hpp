// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <string>

namespace Slic3r { namespace GUI { namespace Slyce {

// Slyce's printer accord (decision 0022): while an AI agent, a script or a replay can drive Slyce, nothing
// physical happens on a printer until a person approves it in a dialog that no automation can see or answer.
//
// It guards the points every route goes through: the network agent's print starts (the Print dialog,
// calibration, multi-device sending, plugins), a print host's "upload and print", and resuming a paused print.
// The Device and Calibration tabs, whose buttons move, heat and print, are hidden from the MCP GUI tools.

// What the person is asked to approve.
enum class PrinterAction { StartPrint, UploadAndPrint, ResumePrint };

struct AccordRequest
{
    PrinterAction action = PrinterAction::StartPrint;
    std::string   printer; // the printer's name or address, as the person knows it (UTF-8)
    std::string   file;    // the job or file name, empty when there is none (UTF-8)
};

// Whether an approval is needed: the automation runtime has started this session (the MCP server is on, or a
// script or replay ran), so a click or call that reaches a printer may not be the person's. UI thread.
bool accord_required();

// True when the action may go ahead: no approval is needed, or the person approved it. Shown as a modal dialog
// named kHiddenFromAutomation, with "Don't approve" as the default button. Any thread: from another thread it
// waits for the UI thread's answer, and answers false when Slyce closes first.
bool request_accord(const AccordRequest& request);

}}} // namespace Slic3r::GUI::Slyce
