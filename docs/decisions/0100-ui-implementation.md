<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0100 — How the floating menu, animations and grids are built

**Status:** Proposed (2026-12-05, Duo 2). Prototype on branch `duo2/ui-prototype`.

## Context

The approved UI ([docs/ui](../ui/README.md)) replaces OrcaSlicer's fixed sidebar with one floating menu
over the 3D view. The menu docks left or right, and holding the middle of its top edge splits it in two,
with a blade-cut animation and a short screen shake. The viewport behind it is a white dot grid, and the
bed keeps its own grid, which switches between 5 cm, 1 cm and 1 mm with zoom.
[0002](0002-ui-stack.md) keeps wxWidgets + OpenGL + ImGui. This record decides *where inside that
stack* each piece is drawn.

What the codebase already has:

- `GLCanvas3D` renders the 3D view. `_render_background()` draws a full-screen quad with the
  `background` shader, so the background is already a shader pass.
- `_render_overlays()` and `NotificationManager` draw ImGui windows inside the same canvas, inside an
  ImGui frame (`ImGuiWrapper::new_frame()` … `end_frame()`). The bundled Dear ImGui is 1.83
  (`deps_src/imgui/imgui.h`), which has rounded filled rects, per-corner flags, draw-list channels and
  foreground/background draw lists.
- `PartPlate::calc_gridlines()` builds the bed grid once as two `GLModel` line sets, thin and bold.
- The Plater's sidebar is a `wxAuiManager` pane (`"sidebar"`) beside the `"main"` pane that holds the
  canvas. `Plater::collapse_sidebar()` hides it.
- Some pages and dialogs are web views (`WebView::CreateWebView`, `WebViewHostDialog`, `WebPanel`).

## Options

### A. Draw it in the OpenGL canvas with ImGui and shaders

The menu is a set of ImGui windows, styled with the draw list. The dot grid is a fragment shader in the
background pass. The bed grid stays `GLModel` lines with one set per zoom level.

- **Stacking:** the menu is part of the canvas's own frame, so it is always over the 3D view, on every
  platform. No native window is involved.
- **Animation:** the canvas already redraws on demand (`request_extra_frame()`,
  `schedule_extra_frame()`). The blade, the slide and the shake are a few frames of ImGui geometry plus an
  offset viewport. The shake can move the 3D scene itself, which no option outside the canvas can do.
- **Input:** ImGui already takes mouse events over its windows before the 3D view
  (`ImGuiWrapper::update_mouse_data`), as the gizmo panels and notifications do.
- **DPI:** ImGui works in physical pixels. Sizes are scaled from the ImGui font size, as the other overlays
  do (`GLCanvas3D::get_scale()`, `ImGuiWrapper::get_font_size()`).
- **Costs:**
  - Every control in the menu (combo boxes, the filament list, later the object list) has to be
    rebuilt in ImGui. The wx sidebar's widgets cannot be reused inside it.
  - Text input in ImGui needs canvas focus.
  - Accessibility (screen readers) is weaker than with native widgets. Not verified how much.
  - There is no backdrop blur. The mockup's panel is 94% opaque, so a blur would barely show; it is
    left out.

### B. Custom-painted wx widgets over or beside the canvas

A `wxPanel` subclass painted with `wxGraphicsContext`, as Orca's `Widgets/` already are.

- **Over the canvas:** the repo's own GUI rules forbid placing wx child windows over a GL canvas (rule 22
  in `.claude/skills/orca-wxwidgets/references/webview-gl-aui-media.md`).
  - On Wayland, EGL draws into a `wl_subsurface` above the canvas widget, so a wx child placed over it is
    hidden (`src/unix/glegl.cpp` in the pinned wx).
  - wxWidgets has open reports of GL canvases overlapping other windows on Wayland ([wx #22580][wx22580],
    [wx #26250][wx26250]).
  - Wine's Wayland driver hit the same class of problem and had to give child windows their own surfaces
    ([Wine MR 6107][wine6107]).
- **Child windows cannot be partly transparent over GL:** the rounded corners and the dots behind the
  panel's edge would not show. MSW gives child windows no per-pixel alpha over a GL surface either; the
  menu would have to be a rectangle.
- **As a floating top-level frame:** Wayland does not let clients position windows (skill,
  `references/platforms.md`), so the menu could not be docked to an edge of the 3D view there.
- **Beside the canvas (an AUI pane):** the 3D view would no longer run behind the menu, which is the point
  of the design.
- **Animation:** wx widgets animate only by repainting on a timer. The skill and decision 0002 already note
  that they do not animate smoothly.
- **Strength:** native text input, IME and accessibility. That is right for separate windows.

### C. The embedded web view

A transparent `wxWebView` page over the canvas, written in HTML and CSS like the mockups.

- **Same native-child problem as B:** a web view is a native child window (WebView2 on Windows, WKWebView
  on macOS, WebKitGTK on Linux), so it stacks no better over GL.
- **Transparency is limited:** WebView2 allows only an opaque or a fully transparent background, not
  semi-transparent ones ([`DefaultBackgroundColor`][wv2bg]). Even a transparent one only shows the window
  behind it, which over a GL child window is not reliable.
- **Backends and runtime:** three engines behave differently (the skill lists the per-backend differences
  in script messages, user scripts and creation order). Windows also needs the WebView2 runtime; without
  it `wxWebView::New()` returns null.
- **Data bridge:** every value in the menu (presets, filaments, toggles) would cross a JSON bridge.
- **Strength:** the mockups' CSS animations could be reused almost as they are. That is why it was
  considered, but it does not survive the stacking problem.

## Decision

**Option A for everything that sits over the 3D view; normal wx windows for everything that is a
window of its own.**

| Piece | Built with | Where |
|---|---|---|
| Floating menu: panels, dock left/right, hold-to-split, blade, join | ImGui windows and draw list | `src/slic3r/GUI/Slyce/FloatingMenu.*`, rendered from `GLCanvas3D::_render_overlays()` |
| Screen shake | Offset `glViewport` for the 3D view and an offset for the dots and panels, for the 420 ms of the cut | `GLCanvas3D::_render_frame()`; the scene cache is skipped while shaking |
| Dot-grid viewport | Fragment shader `slyce_dots` (GLSL 110 and 140) in the background pass, screen space | `resources/shaders/*/slyce_dots.*`, `GLCanvas3D::_render_background()` |
| Adaptive bed grid (5 cm / 1 cm / 1 mm) | Three `GLModel` line sets per plate (every line at 50, 10 and 1 mm), built on first use while the Slyce look is on. Each frame picks the finest step whose lines are at least 40 px apart (DPI-scaled) at the middle of the bed and draws the next coarser step bold | `PartPlate::slyce_grid_level()`, `PartPlate::render_grid()` |
| Red errors, blue notices in the viewport | Restyled ImGui notifications (`NotificationManager`) | Alerts step |
| Settings window, multi-monitor workspace windows | wx windows (`DPIDialog`/`DPIFrame`) with Orca widgets, custom-painted where needed | Later steps |
| Simulate / Design shells | Same rule: in-canvas panels in ImGui, separate windows in wx | Later steps |

The menu is behind a Preferences switch, **"Floating menu (prototype)"** (app-config key
`slyce_floating_menu`), which is off by default. Off leaves the canvas, the sidebar and the background
exactly as before. On collapses the AUI sidebar and draws the menu in the Prepare canvas only. Slicing
is never touched.

### Rules for the in-canvas UI

- Sizes come from the mockups in DIP and are scaled by the ImGui font size (`get_font_size() / 15`),
  because ImGui is in physical pixels.
- Text goes through `_u8L` (ImGui is UTF-8). The source file is listed in `localization/i18n/list.txt`.
- Colours come from the mockups' palette and move into one theme table in the theme step. No accent
  colour: only filament colours, red (`#FF453A`) and blue (`#0A84FF`).
- Animations keep frames coming only while they run, so an idle UI costs no frames. They mark the overlay
  dirty and schedule a 16 ms render timer (`GLCanvas3D::_render_overlays()`); `request_extra_frame()` alone
  is not enough, because `on_idle` reads it only after a render it started itself, and a held, motionless
  mouse sends no events that would start one.
- Animation timing uses the wall clock (`std::chrono::steady_clock`), not `ImGui::GetTime()`: Orca caps
  ImGui's `DeltaTime` at 1/60 s per frame, so ImGui's clock runs slow whenever the canvas draws fewer than
  60 frames a second.
- New shaders are not registered in OpenGL ES builds, which have no `ES/` copy yet. If the shader is
  missing, the background falls back to the old pass.

## Consequences

- The Prepare controls move into ImGui step by step. Until a control is ported, its function stays
  reachable through the classic sidebar (switch off) or through Settings.
- The canvas becomes the main place where Slyce draws its UI, so canvas performance matters more.
  The dot grid is one full-screen pass of a few arithmetic operations per pixel, the same cost as the
  existing gradient pass. Not measured yet.
- Screen readers will not see the in-canvas menu. Not addressed in this record.

## Verification

Built and run on Windows 11 (i7-12700KF, 32 GB, Visual Studio 2026 Community 18.12.1, MSVC v180),
Release, `build_win.bat -s --vs 2026`, on `main` at `6d088334c3` plus this branch. The prototype compiled
without errors or warnings in the new files. Screenshots: [docs/ui/screenshots/0100-prototype](../ui/screenshots/0100-prototype/),
2560 × 1440 at 100 % scaling, the app's light theme.

| Check | Result |
|---|---|
| Switch off (default): Prepare looks as before, sidebar shown, gradient background | Seen (`1-switch-off-classic`) |
| Switch on from Preferences: sidebar collapses, dot grid, menu docked left, live printer and filament names | Seen (`2-docked-left`) |
| Switch state kept after a restart; menu and collapsed sidebar at startup | Seen |
| Dock right / Dock left | Works (`3-docked-right`) |
| Hold the top edge: "keep holding", dashes fill | Seen (`4-holding`) |
| Release after 0.3 s: no split | Works |
| Hold 0.75 s without moving the mouse: blade, then the second panel slides in | Works, left and right dock (`5-blade-cut`, `6-split`, `7-split-from-left`) |
| "join" on either panel | Works |
| Switch off again: sidebar comes back, classic background | Works |
| Preview tab with the switch on: no menu, classic background | Seen |
| Screen shake | Runs (the split waits for it) but cannot be judged from still screenshots; not checked by eye for the edge strip the offset viewport may leave |

Bugs found and fixed while testing: the hold stalled when the mouse stood still (frames were only
requested through `request_extra_frame()`), the animation ran at half speed (ImGui clock, see above),
"join" did not react (it tested the press, not the click), and the grams placeholder was clipped.

**Not verified:**

- **macOS and Linux:** not built or run. The code uses only ImGui, GLSL 110/140 and `glViewport`, which the
  canvas already uses on all three, but that is a reason to expect it to work, not a test.
- **Dark theme, HiDPI (125–200 %) and a second monitor:** not tried.
- **With the switch on:** the Prepare gizmo toolbar keeps its light background over the dark viewport, and
  the view cube and camera buttons at the bottom left draw over the docked menu. Both belong to the theme
  and Prepare steps.
- **Slicing output:** unchanged by construction (no `libslic3r` change); no G-code was compared.
- **Unrelated to the switch:** on the first start, the setup wizard hung the main thread after "Finish"
  with a Bambu Lab P1S selected and stealth mode on; the choices were not saved. Not investigated; the
  later runs closed the wizard instead.

## Sources

- Repo: `.claude/skills/orca-wxwidgets/references/webview-gl-aui-media.md` (rules 22–24, "The ImGui layer
  boundary", WebView backends), `references/platforms.md` (Wayland: no window positioning), `docs/HLSD/design-tab.md`.
- [wxWidgets #22580: wxNotebook can't handle wxGLCanvas correctly on Wayland][wx22580]
- [wxWidgets #26250: wxGLCanvas inside wxPopupWindow positioned incorrectly on EGL+Wayland][wx26250]
- [Wine MR 6107: winewayland, GL/VK rendering in child windows (subsurface obscures child windows)][wine6107]
- [WebView2 `DefaultBackgroundColor`: opaque or fully transparent only][wv2bg]
- [Dear ImGui draw-list API (rounded rects, corner flags)][imdraw]
- Mockup timings and colours: `docs/ui/mockups/Main.dc.html` (hold 650 ms, blade 380 ms, shake 420 ms).

## Licence check

No new dependency. Dear ImGui (MIT) and wxWidgets (wxWindows Library Licence) are already in the tree
and in upstream OrcaSlicer. No fonts or icons are added by this step; Inter and Space Grotesk (SIL OFL
1.1) come with the theme step and will be checked then.

[wx22580]: https://groups.google.com/g/wx-dev/c/IIYdw8z5oyc
[wx26250]: https://groups.google.com/g/wx-dev/c/U6wtBDS0q84
[wine6107]: https://list.winehq.org/archives/list/wine-gitlab@list.winehq.org/thread/GKTJLTLRGA3FCHI6PKL35HPTSGTG64WA
[wv2bg]: https://learn.microsoft.com/en-us/dotnet/api/microsoft.web.webview2.core.corewebview2controller.defaultbackgroundcolor
[imdraw]: https://www.mintlify.com/ocornut/imgui/api/draw-list
