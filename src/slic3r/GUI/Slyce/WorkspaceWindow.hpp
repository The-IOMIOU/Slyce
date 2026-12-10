// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <cstddef>
#include <optional>
#include <string>

#include <wx/gdicmn.h>
#include <wx/string.h>

#include "slic3r/GUI/GUI_Utils.hpp"

class wxWindow;

namespace Slic3r { namespace GUI {

class MainFrame;

namespace Slyce {

// A workspace in its own window, for a second monitor: the Device or the Simulate page of the main tab bar,
// moved out of the book into a frame of its own and put back when the frame closes. The static functions are
// the whole interface; there is at most one window per workspace. See docs/HLSD/slyce-workspaces.md.
class WorkspaceWindow : public DPIFrame
{
public:
    // The key of the workspace the main tab `tab_id` can become, nullptr if that tab does not detach.
    static const char* key_for_tab(const wxString& tab_id);

    // Moves the workspace into its window, or raises the window it is already in. `screen_pos` is where the
    // user dropped it; without one the window opens where it was last. Only while the Slyce look is on.
    static bool detach(const std::string& key, std::optional<wxPoint> screen_pos = std::nullopt);
    // Raises the window holding the page of `tab_id`. False if that tab is not detached.
    static bool raise(const wxString& tab_id);
    static bool is_detached(const wxString& tab_id);
    // The page of `tab_id` while it is detached, nullptr otherwise.
    static wxWindow* detached_page(const wxString& tab_id);
    // Puts the page back in the tab bar and destroys the window. `remember` keeps the workspace marked as
    // detached, so that it opens in its window again on the next start.
    static void redock(const std::string& key, bool remember);
    static void redock_all(bool remember);
    // Detaches the workspaces that were in their own windows when the app was closed.
    static void restore_from_config();
    static void sys_color_changed_all();

    ~WorkspaceWindow() override;

protected:
    void on_dpi_changed(const wxRect& suggested_rect) override;
    void on_sys_color_changed() override;

private:
    WorkspaceWindow(size_t index, MainFrame* frame);

    void adopt(wxWindow* page, std::optional<wxPoint> screen_pos);
    void apply_geometry(std::optional<wxPoint> screen_pos);
    void save_geometry();
    void bring_to_front();

    const size_t m_index;
    MainFrame*   m_frame;
    wxWindow*    m_page { nullptr };
};

} } } // namespace Slic3r::GUI::Slyce
