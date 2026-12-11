<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0017 — Composable presets: quality, strength, and infill per filament

**Status:** Proposed (owner request, 2026-12-05). The filament infill override is in the engine; preset layers
and the quality list are not started.

## Goal

Change one thing without touching the others:

- **Quality presets** (0.08 Extra fine … 0.28 Extra draft) change only layer height and surface quality.
  Walls, infill, supports and adhesion stay as the owner set them.
- **Infill remembered per filament:** the infill pattern (and optionally density) can be saved with a
  filament, so loading that filament brings its infill back, e.g. honeycomb for PLA Tough+, gyroid for TPU.
- **Honeycomb as the owner's default infill.**
- All 26 sparse infill patterns the engine already has (`s_keys_map_InfillPattern` in
  `PrintConfig.cpp`) shown as a visual picker with a one-line note each.

## Design

- **Preset layers.** A process is built from layers applied in order: the system process preset, then a
  *quality* preset (only keys in the quality group), then a *strength* preset (walls, shells, infill),
  then filament overrides, then per-object settings. Each layer stores only its own keys. Today's
  OrcaSlicer process presets are single blocks, so the preset collection and the UI need this layering;
  saved projects keep working because the flattened result is still an ordinary process config.
- **Which keys belong to "quality"** is listed explicitly (layer height, first layer height, line widths,
  seam, precision, ironing, wall generator, and the speeds and accelerations that go with a layer height),
  and a test checks that no strength key is in it.
- **Shells keep their thickness.** When the layer height changes, top and bottom shells are held by
  thickness in mm (the engine already has `top_shell_thickness` and `bottom_shell_thickness`), so a finer
  quality does not make the part weaker.
- **Filament infill override.** A filament preset gains optional "infill pattern" and "infill density"
  keys, empty by default (use the process). Set, they win over the process for parts printed with that
  filament. This follows the same pattern as the existing filament overrides for retraction and ironing.
  The keys are `filament_sparse_infill_pattern` and `filament_sparse_infill_density` (nil = off). They
  are resolved once, when the print regions are built (`apply_filament_infill_override` in
  `PrintApply.cpp`), so all slicing code reads one value. The filament that counts is the one printing
  the region's sparse infill (`sparse_infill_filament_id`, painting included). A pattern or density set on
  the object, a part, a modifier, a material or a layer range wins over the filament, as the layer order
  above says. With every override off, the regions are exactly what the process alone gives.
- **Honeycomb default without breaking Bambu parity.** Bambu's system presets stay exactly as Bambu ships
  them ([0011](0011-bambu-presets.md)), so G-code parity holds. The owner's default comes from a Slyce
  *user* strength preset ("My strong", honeycomb) that is applied on top and can be changed at any time.
  Honeycomb prints slower than grid on fast printers (many direction changes); the picker says so.

## Testing

- Switching quality presets changes no key outside the quality list.
- A filament with an infill override slices with that pattern; without one, the process pattern is used.
- With no user layers, the flattened config equals the system preset (parity unaffected).
