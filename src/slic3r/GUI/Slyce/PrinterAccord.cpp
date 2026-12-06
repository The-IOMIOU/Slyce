// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "PrinterAccord.hpp"

#include "slic3r/GUI/GUI.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/Mcp/WindowNames.hpp"
#include "slic3r/GUI/MsgDialog.hpp"
#include "slic3r/GUI/format.hpp"

#include <boost/log/trivial.hpp>
#include <wx/app.h>
#include <wx/thread.h>

#include <chrono>
#include <future>
#include <memory>

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {

wxString action_text(PrinterAction action)
{
    switch (action) {
    case PrinterAction::StartPrint: return _L("Start a print");
    case PrinterAction::UploadAndPrint: return _L("Upload a file and start printing it");
    case PrinterAction::ResumePrint: return _L("Resume the paused print");
    }
    return {};
}

// UI thread.
bool ask_person(const AccordRequest& request)
{
    if (!accord_required())
        return true;

    wxString details = action_text(request.action);
    if (!request.printer.empty())
        // TRN %1% is a printer's name or network address.
        details += "\n" + format_wxstr(_L("Printer: %1%"), from_u8(request.printer));
    if (!request.file.empty())
        // TRN %1% is the name of the file or print job.
        details += "\n" + format_wxstr(_L("File: %1%"), from_u8(request.file));

    // TRN %1% lists the action, the printer and the file, one per line.
    const wxString message = format_wxstr(_L("An AI agent, a script or a replay can control Slyce right now, so Slyce asks you "
                                             "before anything reaches a printer.\n\n%1%\n\nApprove only if you started this "
                                             "yourself or want it to happen."),
                                          details);
    wxWindow* parent = wxGetApp().mainframe;
    MessageDialog dialog(parent, message, _L("Approve printer action"), wxOK | wxCANCEL | wxICON_WARNING);
    // The person's own question: no MCP tool, replay step or auto-answer rule can see or answer it.
    dialog.SetName(Mcp::kHiddenFromAutomation);
    dialog.SetButtonLabel(wxID_OK, _L("Approve"));
    dialog.SetButtonLabel(wxID_CANCEL, _L("Don't approve"), true);
    const bool approved = dialog.ShowModal() == wxID_OK;
    BOOST_LOG_TRIVIAL(info) << "Printer accord: " << (approved ? "approved" : "not approved") << " (action "
                            << int(request.action) << ", printer " << request.printer << ")";
    return approved;
}

} // namespace

bool accord_required()
{
    return wxGetApp().automation_if_started() != nullptr;
}

bool request_accord(const AccordRequest& request)
{
    if (wxTheApp == nullptr)
        return false;
    if (wxThread::IsMain())
        return ask_person(request);

    // From a worker (a print job, an upload): ask on the UI thread and wait for the answer.
    auto answer = std::make_shared<std::promise<bool>>();
    std::future<bool> result = answer->get_future();
    wxGetApp().CallAfter([answer, request]() {
        bool approved = false;
        try {
            approved = !wxGetApp().is_closing() && ask_person(request);
        } catch (...) {
            approved = false;
        }
        answer->set_value(approved);
    });
    while (result.wait_for(std::chrono::milliseconds(250)) != std::future_status::ready) {
        // Closing never runs the question: don't keep the worker waiting for it.
        if (wxTheApp == nullptr || wxGetApp().is_closing())
            return false;
    }
    return result.get();
}

}}} // namespace Slic3r::GUI::Slyce
