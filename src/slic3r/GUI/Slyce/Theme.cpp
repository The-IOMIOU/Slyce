// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Theme.hpp"

#include "FloatingMenu.hpp"

#include <wx/string.h>

#include "libslic3r/Utils.hpp"

namespace Slic3r { namespace GUI { namespace Slyce { namespace Theme {

bool active() { return FloatingMenu::enabled(); }

wxFont ui_font(const wxFont& orca)
{
#ifdef _WIN32
    if (!active())
        return orca;
    static const bool registered = wxFont::AddPrivateFont(wxString::FromUTF8(resources_dir() + "/fonts/Inter-Regular.ttf")) &&
                                   wxFont::AddPrivateFont(wxString::FromUTF8(resources_dir() + "/fonts/Inter-SemiBold.ttf"));
    wxFont font(orca);
    if (registered && font.SetFaceName("Inter"))
        return font;
#endif
    return orca;
}

std::string toolbar_background(bool is_dark)
{
    if (active())
        return "slyce_toolbar_background.png";
    return is_dark ? "toolbar_background_dark.png" : "toolbar_background.png";
}

} } } } // namespace Slic3r::GUI::Slyce::Theme
