<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# Slyce UI: brief for Duo 2

**Owner of this work:** Duo 2 (Sergiu + his Claude). **Owner of the project:** Tiberiu.
**Status:** handed over 2026-12-05. The look below is approved by the owner; nothing of it is in the app
yet. How the two duos work together, and what Duo 1 is doing meanwhile, is in
[docs/collab](../collab/README.md).

The job is to turn the mockups below into the real Slyce interface, inside the existing OrcaSlicer GUI
(wxWidgets + OpenGL, [decision 0002](../decisions/0002-ui-stack.md)). The mockups are web pages: they
define the look and behaviour, not the code.

## Reference pictures

Rendered from the approved mockups at 1440 × 900 (multi-monitor at 1600 × 760).

| Board | Picture | What it shows |
|---|---|---|
| Prepare | [prepare.png](reference/prepare.png) | The single floating menu docked left, dot-grid viewport, bed with its grid, red alert, blue notice, filament grams left, print styles, process toggles |
| Prepare, split | [prepare-split.png](reference/prepare-split.png) | The same menu after "hold to split": two panels, the second docked on the other side |
| Prepare, docked right | [prepare-docked-right.png](reference/prepare-docked-right.png) | Menu docked right, viewport zoomed in, bed grid switched to 1 cm |
| Simulate | [simulate.png](reference/simulate.png) | Test picker, pressure emitter, material from filament, failure report, ranked scenarios, safe rating, failure playback in real time / 10× / 100× slower |
| Design (CAD) | [design-cad.png](reference/design-cad.png) | Laid out like Fusion ([0018](../decisions/0018-design-workspace-fusion-parity.md)), as floating panels in the same places: switcher top left, tabs and grouped menus across the top (Create menu open), browser left, view cube and Extrude panel right, navigation bar bottom centre, timeline along the bottom |
| Design, sketching | [design-sketch.png](reference/design-sketch.png) | The SKETCH tab with Create / Modify / Constraints, the sketch palette on the right, a dimensioned sketch |
| Settings: Strength | [settings-strength.png](reference/settings-strength.png) | Settings window with tabs, Global / per-object scopes, Simple / Advanced / Expert, all 26 infill patterns with honeycomb as default, "remember for this filament" |
| Settings: Quality | [settings-quality.png](reference/settings-quality.png) | Quality presets 0.08–0.28 mm that change only layer height and surface quality |
| Multi-monitor | [multi-monitor.png](reference/multi-monitor.png) | Workspaces dragged onto other screens, each running at the same time |

The mockups themselves are in [mockups/](mockups/) and run in any browser: open a `*.dc.html` file
directly (they load the Inter and Space Grotesk fonts from Google Fonts, so stay online). `support.js` is
a small stand-in runtime written for these files. A start state can be put in the address, for example
`Main.dc.html#state={"phase":"split"}` or `Settings.dc.html#state={"tab":"Quality"}`. Hold the top edge
of the Prepare menu to see the split animation; the buttons work.

Numbers in the mockups (psi, grams, scenario names, layer numbers) are illustrations, not results.

## The owner's requirements

Taken from the owner's own words (2026-12-05). They are the acceptance criteria; the mockups show one
way to meet them.

**Look**
- Premium. Monochrome black and white on a neutral black/graphite base, **not** blue-tinted.
- Colour is reserved for meaning, so it pops and gets read at once:
  - the filaments' own colours;
  - **red** for errors (e.g. floating regions, failures);
  - **blue** for other important notices (e.g. "Wave overhangs could print the toe cap without
    support").
  - Nothing else is coloured; there is no accent colour.
- White dot grid behind the viewport.
- The bed keeps its own grid, which adapts to zoom: 5 cm far out, then 1 cm, then 1 mm close in.
- Softer secondary text.

**Layout**
- **One** floating menu instead of the fixed side bars, movable: dock it left or right.
- **Hold to split.** Holding the middle of the menu's top edge splits it into two panels, with a blade-cut
  animation and a short screen shake. A soft hint says "hold to split"; holding again (or "join") brings
  it back to one.
- **Multi-monitor mode.** Each workspace (Prepare, Simulate, Device, Design) can be dragged out to its own
  window or screen, and they all run at the same time.

**Settings**
- A ton of settings and tabs, at least as many as Bambu Studio:
  - quality, strength, speed, support, adhesion, styles, multimaterial, others;
  - search;
  - Simple / Advanced / Expert;
  - global and per-object scopes;
  - a dot marking changed values.
- Print styles to pick from: standard, fuzzy skin, vase, non-planar, ironed top, and more, each with its
  own options.
- All 26 sparse infill patterns of the engine, shown as tiles. **Honeycomb is the default**, and the
  pattern can be saved per filament so it comes back when that filament is loaded.
  See [0017](../decisions/0017-composable-presets.md).
- Layer-height presets that change only layer height and quality, never infill or strength.
- Filament grams left per spool, shown next to each filament ([0016](../decisions/0016-filament-inventory.md)).

**Simulate and Design**
- Simulate: the destruction-system layout in [0004](../decisions/0004-fea-solver.md). The solver is not
  built yet. Duo 2 builds the panels, playback controls and report layout with placeholder data, and Duo 1
  connects them later.
- Design: the CAD workspace must work like Autodesk Fusion so its users need no learning: same layout,
  tool names, menus and shortcuts, as floating panels in Fusion's places, with our own icons
  ([0018](../decisions/0018-design-workspace-fusion-parity.md) has every menu and key).

## Constraints

- **Stay in the existing stack unless a decision record says otherwise.** OrcaSlicer's GUI is wxWidgets
  with an OpenGL 3D scene (`src/slic3r/GUI/`). Floating translucent panels, animations and the dot grid
  can be drawn in the OpenGL canvas, done with custom-painted wx widgets, or done with an embedded web
  view (OrcaSlicer already embeds one for some pages). Each has trade-offs (cross-platform behaviour,
  DPI, input, performance). Research them first and write the choice up as a decision record before the
  bulk of the code.
- **Cross-platform.** It must work on Windows, macOS and Linux. Read the repo's `orca-wxwidgets` skill
  (`.claude/skills/`) before touching GUI code.
- **Off means unchanged.** Engine settings, project files and printer profiles must stay compatible. The
  UI work must not change slicing output.
- **No Bambu Lab or Autodesk branding or assets.** Printer and filament names as text are fine. Icons
  must be our own or under a licence compatible with AGPL-3.0, checked and listed.
- **Fonts.** Inter and Space Grotesk are under the SIL Open Font License; confirm before bundling and
  list them in the licence table in [docs/decisions/README.md](../decisions/README.md).
- **Headers.** Every new file starts with `Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0`.
- **Translatable strings.** All user-visible text goes through `_L()` and follows the rules in
  [AGENTS.md](../../AGENTS.md).
- **Tests and verification.** Include screenshots of each finished step on Windows at least, and keep the
  existing test suites passing.

## Suggested order

1. **Research and decision record** on how to build the floating menu, animations and grids in this
   codebase. Prototype the hardest bit first: a floating, dockable, splittable panel over the 3D view.
2. **Theme:** monochrome dark palette, type, softer text, red and blue notice styles, dot-grid viewport,
   adaptive bed grid.
3. **Floating menu:** dock left/right, hold to split with the blade and shake, join.
4. **Prepare** workspace inside the menu: printer, filaments with grams left, print styles, process
   toggles, Slice.
5. **Settings window:** tabs, search, modes, scopes, infill tiles, quality presets.
6. **Alerts:** red errors and blue notices in the viewport, wired to the existing slicing warnings.
7. **Multi-monitor:** detachable workspace windows.
8. **Simulate and Design** shells with placeholder data.

Each step lands on its own branch and goes to the owner as a pull request (see [docs/collab](../collab/README.md)).
