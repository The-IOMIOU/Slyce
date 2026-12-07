<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# Brief for Duo 2: restyle every screen, not only the canvas

From the owner, after trying the build of 2026-12-06 (`duo1/integration`: Sergiu's theme with the floating
menu switched on):

> ui is good ish, but it still says orca slicer, and it still looks just like bambu slicer like 1:1 in any
> other tab, its meant to revamp everything, every lil thing, top bar too, when u slice and have 2 menus, u
> can drag them and resize them

The owner decided that Duo 2 does this work. Duo 1 has only done the renaming (below).

## What the owner wants

- **Every screen in the Slyce look,** with nothing left that looks like Bambu Studio or OrcaSlicer. The
  target is the approved mockups ([README](README.md), and the "Slyce premium UI direction" canvas, which
  has the Design and Settings boards).
- **The top bar too:** the File button, save, undo and redo, the Calibration button, the tab strip, and the
  slice and print buttons. Those two buttons are still Bambu green.
- **Preview after slicing:** the two panels there must be **draggable and resizable**. Those are the left
  sidebar and the G-code legend with the estimates, or the floating menu if it replaces the sidebar.
- Earlier owner directions still apply. They are recorded in the memory notes and the mockups:
  - monochrome black and white, with colour only for filament colours;
  - red for errors, blue for important notices;
  - hold to split the menu;
  - the bed grid adapts 1 mm / 1 cm / 5 cm with zoom;
  - a print-style picker.

## Screens still in the old look (checked in the 2026-12-06 build)

| Screen | Where in the code |
|---|---|
| Top bar: File, save, undo, redo, Calibration, title | `BBLTopbar.cpp`, `MainFrame.cpp` (`slyce_apply_theme`) |
| Tab strip and the Slice plate / Print plate buttons | `Notebook.cpp`, `MainFrame.cpp`, `Widgets/SideButton.cpp` |
| Prepare sidebar: Printer, Filament, Process panels | `Plater.cpp` (sidebar), `PresetComboBoxes.cpp`, `Widgets/*` |
| Settings pages (Quality, Strength, Support, …) | `Tab.cpp`, `OptionsGroup.cpp`, `Field.cpp` |
| Object list | `GUI_ObjectList.cpp`, `ObjectDataViewModel.cpp` |
| Preview: legend, estimates, layer and move sliders | `GCodeViewer.cpp` (ImGui legend), `IMSlider.cpp` |
| Device, Project, Calibration tabs | `StatusPanel.cpp` and others, `ProjectPanel.cpp`, `CalibrationPanel.cpp` |
| Home page and setup wizard (web pages) | `resources/web/homepage`, `resources/web/guide` |
| Dialogs: Preferences, preset editors, message boxes | `Preferences.cpp`, `ParamsDialog.cpp`, `MsgDialog.cpp` |
| Icons and the app icon (still Orca's) | `resources/images/*.svg`, `OrcaSlicer*.ico/png/svg` |

## Done by Duo 1 (don't redo)

Renaming, on `duo1/integration`:
- Every translated string that names the app says "Slyce", in every language. The rule is one function,
  `I18N::brand` in `src/slic3r/GUI/I18N.cpp`; all `_L` / `_u8L` / `_L_CONTEXT` / `_L_PLURAL` calls go
  through it.
- Credits, OrcaSlicer's history and copyright, OrcaSlicer's update channels, and its services and models
  (Orca Cloud, Orca Cube, …) keep their names.
- The window title, dialog captions, the About box (`SLIC3R_APP_FULL_NAME`) and the file-association
  description also say "Slyce".
- Still Orca's, for compatibility (decision 0009): `SLIC3R_APP_KEY`, the executable name, the registry
  ProgID and the icons. **A Slyce logo and app icon are a design task for Duo 2.**
