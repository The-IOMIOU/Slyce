// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "WorkspaceWindow.hpp"

#include <algorithm>
#include <array>

#include <wx/display.h>
#include <wx/event.h>
#include <wx/iconbndl.h>
#include <wx/sizer.h>
#include <wx/window.h>

#include "libslic3r/AppConfig.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/Monitor.hpp"
#ifdef __WXGTK__
#include "slic3r/GUI/LinuxDisplayBackend.hpp"
#endif
#include "FloatingMenu.hpp"
#include "SimulatePanel.hpp"
#include "Theme.hpp"

namespace Slic3r { namespace GUI { namespace Slyce {

namespace {

struct Workspace { const char* key; const char* tab_id; const char* title; const char* icon; };

// The workspaces that can leave the main window, in the order they are redocked.
const std::array<Workspace, 2> WORKSPACES { {
    { "simulate", TAB_ID_SIMULATE, L("Simulate"), "tab_simulate_active" },
    { "device", TAB_ID_MONITOR, L("Device"), "tab_monitor_active" },
} };

std::array<WorkspaceWindow*, 2> s_windows {};

// DIP.
const wxSize DEFAULT_SIZE(1440, 860); // the mockups' size; clamped to the display
const wxSize MINIMUM_SIZE(640, 480);

// App-config keys: the window's rectangle, and whether the workspace is in its window.
std::string rect_key(size_t i) { return std::string("slyce_workspace_") + WORKSPACES[i].key; }
std::string detached_key(size_t i) { return rect_key(i) + "_detached"; }

std::optional<size_t> index_of_tab(const wxString& tab_id)
{
    for (size_t i = 0; i < WORKSPACES.size(); ++i)
        if (tab_id == WORKSPACES[i].tab_id)
            return i;
    return std::nullopt;
}

std::optional<size_t> index_of_key(const std::string& key)
{
    for (size_t i = 0; i < WORKSPACES.size(); ++i)
        if (key == WORKSPACES[i].key)
            return i;
    return std::nullopt;
}

} // namespace

const char* WorkspaceWindow::key_for_tab(const wxString& tab_id)
{
    const std::optional<size_t> i = index_of_tab(tab_id);
    return i ? WORKSPACES[*i].key : nullptr;
}

bool WorkspaceWindow::detach(const std::string& key, std::optional<wxPoint> screen_pos)
{
    const std::optional<size_t> i = index_of_key(key);
    MainFrame* frame = wxGetApp().mainframe;
    if (!i || frame == nullptr || wxGetApp().is_closing() || !FloatingMenu::enabled())
        return false;
    if (s_windows[*i] != nullptr) {
        s_windows[*i]->bring_to_front();
        return true;
    }
    wxWindow* page = frame->slyce_take_page(WORKSPACES[*i].tab_id);
    if (page == nullptr)
        return false;
    s_windows[*i] = new WorkspaceWindow(*i, frame);
    s_windows[*i]->adopt(page, screen_pos);
    if (AppConfig* cfg = wxGetApp().app_config)
        cfg->set_bool(detached_key(*i), true);
    return true;
}

bool WorkspaceWindow::raise(const wxString& tab_id)
{
    const std::optional<size_t> i = index_of_tab(tab_id);
    if (!i || s_windows[*i] == nullptr)
        return false;
    s_windows[*i]->bring_to_front();
    return true;
}

bool WorkspaceWindow::is_detached(const wxString& tab_id) { return detached_page(tab_id) != nullptr; }

wxWindow* WorkspaceWindow::detached_page(const wxString& tab_id)
{
    const std::optional<size_t> i = index_of_tab(tab_id);
    return i && s_windows[*i] != nullptr ? s_windows[*i]->m_page : nullptr;
}

void WorkspaceWindow::redock(const std::string& key, bool remember)
{
    const std::optional<size_t> i = index_of_key(key);
    if (!i || s_windows[*i] == nullptr)
        return;
    WorkspaceWindow* window = s_windows[*i];
    s_windows[*i] = nullptr;

    window->save_geometry();
    if (AppConfig* cfg = wxGetApp().app_config)
        cfg->set_bool(detached_key(*i), remember);

    if (wxWindow* page = window->m_page) {
        window->m_page = nullptr;
        page->Hide();
        window->GetSizer()->Detach(page);
        const Workspace& workspace = WORKSPACES[*i];
        window->m_frame->slyce_return_page(workspace.tab_id, page, _L(workspace.title), workspace.icon);
    }
    window->Hide();
    window->Destroy();
}

void WorkspaceWindow::redock_all(bool remember)
{
    for (const Workspace& workspace : WORKSPACES)
        redock(workspace.key, remember);
}

void WorkspaceWindow::restore_from_config()
{
    const AppConfig* cfg = wxGetApp().app_config;
    if (cfg == nullptr || !FloatingMenu::enabled())
        return;
    for (size_t i = 0; i < WORKSPACES.size(); ++i)
        if (cfg->get_bool(detached_key(i)))
            detach(WORKSPACES[i].key);
}

void WorkspaceWindow::sys_color_changed_all()
{
    for (WorkspaceWindow* window : s_windows)
        if (window != nullptr)
            window->on_sys_color_changed();
}

// No parent: an owned frame would minimise with the main window and stay on top of it.
WorkspaceWindow::WorkspaceWindow(size_t index, MainFrame* frame)
    : DPIFrame(nullptr, wxID_ANY, _L(WORKSPACES[index].title), wxDefaultPosition, wxDefaultSize, wxDEFAULT_FRAME_STYLE)
    , m_index(index)
    , m_frame(frame)
{
    SetBackgroundColour(Theme::bg());
    SetIcons(frame->GetIcons());
    // Not SetSizerAndFit(): the page arrives later, and its best size must not size the window.
    SetSizer(new wxBoxSizer(wxVERTICAL));
    SetMinSize(FromDIP(MINIMUM_SIZE));

    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { redock(WORKSPACES[m_index].key, false); });
    // The main window's shortcuts work here too.
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
        if (!m_frame->slyce_global_shortcut(e))
            e.Skip();
    });
}

WorkspaceWindow::~WorkspaceWindow()
{
    if (s_windows[m_index] == this)
        s_windows[m_index] = nullptr;
}

void WorkspaceWindow::adopt(wxWindow* page, std::optional<wxPoint> screen_pos)
{
    m_page = page;
    page->Reparent(this);
    GetSizer()->Add(page, 1, wxEXPAND);
    apply_geometry(screen_pos);
    // The window first: a lazy page activates its panel only inside a shown window.
    Show();
    page->Show(true);
    Layout();
    wxGetApp().UpdateFrameDarkUI(this);
    Raise();
}

void WorkspaceWindow::apply_geometry(std::optional<wxPoint> screen_pos)
{
    wxRect rect(wxPoint(0, 0), FromDIP(DEFAULT_SIZE));
    bool   maximized  = false;
    bool   positioned = false;
    const AppConfig* cfg = wxGetApp().app_config;
    if (cfg != nullptr && cfg->has(rect_key(m_index))) {
        if (const auto metrics = WindowMetrics::deserialize(cfg->get(rect_key(m_index)))) {
            rect       = metrics->get_rect();
            maximized  = metrics->get_maximized();
            positioned = true;
        }
    }

#ifdef __WXGTK__
    // Wayland has no global coordinates and ignores window positions.
    if (is_running_on_wayland()) {
        SetSize(rect.GetSize());
        Maximize(maximized);
        return;
    }
#endif

    if (screen_pos) {
        // Under the pointer, as if the window had been dragged there by its title bar.
        rect.SetPosition(*screen_pos - FromDIP(wxPoint(100, 15)));
        maximized  = false;
        positioned = true;
    }

    // Keep the window on a display that is still connected.
    int display = wxNOT_FOUND;
    if (positioned)
        display = wxDisplay::GetFromPoint(screen_pos ? *screen_pos : wxPoint(rect.x + rect.width / 2, rect.y + rect.height / 2));
    const wxRect area = wxDisplay(display == wxNOT_FOUND ? 0u : static_cast<unsigned int>(display)).GetClientArea();
    rect.width  = std::min(rect.width, area.width);
    rect.height = std::min(rect.height, area.height);
    rect.x      = std::clamp(rect.x, area.x, area.x + area.width - rect.width);
    rect.y      = std::clamp(rect.y, area.y, area.y + area.height - rect.height);

    SetSize(rect.GetSize());
    if (positioned)
        SetPosition(rect.GetPosition());
    else
        CentreOnScreen();
    Maximize(maximized);
}

void WorkspaceWindow::save_geometry()
{
    AppConfig* cfg = wxGetApp().app_config;
    // A minimised window has no rectangle worth restoring.
    if (cfg == nullptr || IsIconized())
        return;
    cfg->set(rect_key(m_index), WindowMetrics::from_window(this).serialize());
}

void WorkspaceWindow::bring_to_front()
{
    if (IsIconized())
        Iconize(false);
    Show();
    Raise();
}

void WorkspaceWindow::on_dpi_changed(const wxRect&)
{
    if (auto* simulate = dynamic_cast<SimulatePanel*>(m_page))
        simulate->msw_rescale();
    else if (MonitorPanel* monitor = MonitorPanel::if_built(); monitor != nullptr && monitor->GetParent() == m_page)
        monitor->msw_rescale();
    SetMinSize(FromDIP(MINIMUM_SIZE));
    Layout();
    Refresh();
}

// The pages recolour themselves from MainFrame::on_sys_color_changed(). The frame and the generic
// dark-mode walk, which does not reach a detached page from the main window, are done here.
void WorkspaceWindow::on_sys_color_changed()
{
    wxGetApp().UpdateFrameDarkUI(this);
    Refresh();
}

} } } // namespace Slic3r::GUI::Slyce
