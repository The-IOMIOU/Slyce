// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

#include <string>

#include <wx/colour.h>
#include <wx/font.h>

namespace Slic3r { namespace GUI { namespace Slyce { namespace Theme {

// The Slyce look (docs/ui): neutral black and graphite, no accent colour. It is on only while the
// "Floating menu (prototype)" switch is on, so with the switch off every caller keeps Orca's colours.
bool active();

// Palette of the approved mockups (docs/ui/mockups/Main.dc.html).
inline wxColour bg()        { return wxColour(10, 10, 11); }    // #0A0A0B, title bar and viewport
inline wxColour surface()   { return wxColour(20, 20, 21); }    // #141415, panels
inline wxColour hover()     { return wxColour(35, 35, 37); }    // #232325
inline wxColour selected()  { return wxColour(44, 44, 46); }    // #2C2C2E
inline wxColour text()      { return wxColour(242, 242, 242); } // #F2F2F2
inline wxColour text_soft() { return wxColour(161, 161, 166); } // #A1A1A6

// `slyce` while the theme is on, otherwise `orca`.
inline wxColour pick(const wxColour& slyce, const wxColour& orca) { return active() ? slyce : orca; }

// `orca` in Inter while the theme is on (Windows only for now: on Linux, registering a private font after
// Pango has cached its font map can crash, see Label::initSysFont; macOS needs it declared in Info.plist).
wxFont ui_font(const wxFont& orca);

// Background image of the in-canvas toolbars: a rounded, translucent graphite pill while the theme is on.
std::string toolbar_background(bool is_dark);

} } } } // namespace Slic3r::GUI::Slyce::Theme
