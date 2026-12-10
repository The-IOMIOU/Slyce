// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

namespace Slic3r { namespace GUI {

class GLCanvas3D;

namespace Slyce {

// The mockup's alerts (docs/ui, Main.dc.html): slicing, plate and validation errors as red cards and their
// warnings as blue notices, stacked at the top centre of the 3D view, below the in-canvas toolbar. They are
// Orca's own notifications (NotificationManager), which skips drawing them while the Slyce look is on;
// a card's button runs the notification's link ("Jump to", "Show" ...) and x closes it.
// Called inside the canvas's ImGui frame.
void render_alerts(GLCanvas3D& canvas);

} } } // namespace Slic3r::GUI::Slyce
