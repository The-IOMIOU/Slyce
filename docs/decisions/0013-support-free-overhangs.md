<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0013 — Support-free overhangs (arc / wave overhangs)

**Status:** Ported on branch `wave-overhangs` (2026-11-20, verified 2026-12-04, see "Verification"). Not yet
test-printed, so not yet claimed to work on a printer.

## Goal

Print horizontal (up to 90°) overhangs with no support material, by laying down rings that each bond
to the previous ring in the same layer, spreading outward from the supported edge.

## What exists

| Work | What it is | Code | Licence |
| --- | --- | --- | --- |
| Steven McCulloch, *Arc Overhang* (2022) | The original technique: concentric arcs grown from the supported edge. Python, generates G-code for one overhang. | [stmcculloch/arc-overhang](https://github.com/stmcculloch/arc-overhang) (~480★) | GPL-3.0 |
| CNC Kitchen fork | Tuning of the above, documented in [CNC Kitchen's write-up](https://www.cnckitchen.com/blog/arc-overhangs-in-prusaslicer) | [CNCKitchen/arc-overhang](https://github.com/CNCKitchen/arc-overhang) | GPL-3.0 |
| Nicolai Wachenschwan, PrusaSlicer integration | Post-processing script: finds bridge-infill regions in PrusaSlicer G-code and replaces them with arcs ([Hackaday, 2023](https://hackaday.com/2023/02/28/arc-overhangs-in-prusaslicer-are-a-simple-script-away)) | [nicolai-wachenschwan/arc-overhang-prusaslicer-integration](https://github.com/nicolai-wachenschwan/arc-overhang-prusaslicer-integration) (~370★) | GPL-3.0 |
| **WaveOverhangs** (2026) | A fork of **OrcaSlicer** that builds the rings natively in the slicer: a seed band along the supported edge, then wavefronts offset outward, each bonding to the last ([Hackaday, 2026](https://hackaday.com/2026/04/28/new-slicer-enables-horizontal-overhangs-without-support/), [site](https://waveoverhangs.com/)). 30+ settings, Smart / Monotonic / ZigZag traversal, wall carving, end-of-line retraction, corner-aware spacing, per-region perimeter speed. | [dennisklappe/OrcaSlicer-WaveOverhangs](https://github.com/dennisklappe/OrcaSlicer-WaveOverhangs) (~600★, 69 commits, active Oct 2026) | AGPL-3.0 |
| OrcaSlicer "make overhang printable" | Already in Slyce: reshapes steep overhangs into printable cones. A different idea: it changes the geometry instead of printing the overhang flat. | in tree | AGPL-3.0 |

**Credits** (from the fork's source headers and README): wave-overhang algorithm by **Janis A. Andersons**,
building on the arc-overhang algorithm by **Steven McCulloch**, who also wrote the PrusaSlicer integration
([stmcculloch/PrusaSlicer-WaveOverhangs](https://github.com/stmcculloch/PrusaSlicer-WaveOverhangs)); OrcaSlicer
port by **Dennis Klappe**. Research: *Wave-Inspired Path-Planning Strategy for Support-Free Horizontal
Overhangs in FDM* (2026), SSRN preprint, [doi:10.2139/ssrn.6640458](https://doi.org/10.2139/ssrn.6640458),
dataset [doi:10.17632/xhw8xkjyc2.1](https://data.mendeley.com/datasets/xhw8xkjyc2/1). The early "Kaiser LaSO"
generator was later removed from the fork; only the Andersons algorithm remains. These credits stay in the
ported source files.

Known limitation stated by the fork (`docs/LIMITATIONS.md`): warping of laterally supported overhangs, a
coupled thermal/mechanical problem that cooling alone does not solve.

## Decision

Port **WaveOverhangs** into Slyce.

- **Same codebase.** It is an OrcaSlicer fork, so its code drops into Slyce with adaptation rather than
  a rewrite, and the licence is the same (AGPL-3.0).
- **Self-contained.** The generator lives in its own directory (`WaveOverhangs/`) behind one entry
  point, so it becomes the first overhang technique in Slyce's "printing techniques are plugins" design
  ([ARCHITECTURE.md](../ARCHITECTURE.md)), next to OrcaSlicer's cone method.
- **Proven in use**, with an active issue tracker and community gallery, versus the arc-overhang scripts
  that work on finished G-code only.

## Scope of the port (from the fork's main commit `7bf6ee788` and later fixes)

New: `src/libslic3r/WaveOverhangs/WaveOverhangs.{hpp,cpp}` (≈980 lines at the fork's current head). Hooks: `PerimeterGenerator.cpp`, `PrintObject.cpp`, `GCode.cpp`,
`GCode/CoolingBuffer.cpp`, `Support/TreeSupport.cpp`, `PrintConfig.{hpp,cpp}` (settings),
`GUI/Tab.cpp`, `GUI/ConfigManipulation.cpp`. The fork's base is older than Slyce's (v2.5.1), so each hook
is re-applied by hand, not cherry-picked blindly. Branding, update-check and CI changes from the fork are
not taken.

## Testing (before calling it working)

- Unit tests on the generators: rings stay inside the overhang, each ring touches the previous one,
  growth stops when the area saturates.
- Settings off ⇒ G-code unchanged (parity harness, all Bambu cases).
- Real test prints on the P1S and P2S of the fork's reference overhang models, with photos and notes in
  `docs/overhangs/`, as the brief requires for non-planar work. No "works" claim before those prints.

## Port notes

Taken from the fork at `0e44f2bcef`: the 36 wave-overhang commits (src and tests only), applied in order on
the fork's base `3e4af2c723` to isolate them from its other changes, then merged onto Slyce with a 3-way
apply. Not taken: branding (app name, window titles, About box, version header), the X2D printer port,
config import from other slicers, the update checker, Wayland/Linux crash and locale fixes, GStreamer
build changes.

Adaptations to Slyce's newer code, each marked `// Slyce:` or `// Orca/Slyce:` in the source:

- **Parallel wall generation.** Slyce generates Arachne wall islands in parallel and commits them in island
  order. The fork's per-island marker (`m_island_loops_begin`) and its two-argument
  `apply_extra_perimeters(infill, island)` now run in that ordered commit loop, with the island outline
  kept in the per-island result. The classic generator is still serial and needed no change.
- **Parallel region classification.** The fork's wave "shadow" pass accumulates into per-layer masks shared
  by every region; inside Slyce's parallel region loop that would be a data race. It runs as its own
  serial pass right after that loop, before anything reads the masks.
- **Vertical-shell seed masking.** Slyce computes top and bottom shell seeds in parallel tasks; the wave
  mask is applied after each union (the difference of a union equals the union of the per-region differences).
- **Cooling buffer flags.** The fork's wave fan flags used bits 21/22, which Slyce uses for belt printers;
  moved to 23/24. The fork's fix for `G4` dwell parsing (`npos` checks) is kept, with Slyce's locale-safe
  number parsing.
- **G-code.** The wave prologue (debug markers, wave travel speed, fan and nozzle-temperature scopes) sits
  at the start of `_extrude_piece` (Slyce split `_extrude` for belt printers) and the fork's epilogue merged
  at its end. The wave travel-speed override is passed through Slyce's reworked travel code. Speed
  overrides clear Slyce's `requires_segmented_extrusion` (the fork's `variable_speed`). The debug header
  block prints Slyce's version instead of the fork's.
- **3D extrusion paths.** Slyce's `ExtrusionPath::polyline` is a `Polyline3`: wave paths are built as
  planar `Polyline3`s, and wall clipping works on a 2D copy. Z-contoured paths (Slyce's ZAA feature) are left
  unclipped rather than flattened.
- **Settings.** The 38 wave settings are registered in Slyce's process option list; the fork's copy of the
  old `wall_filament` option is dropped (Slyce renamed it `outer_wall_filament_id`).

## Verification

Done on 2026-12-04 with a Release build of the branch:

- **Unit tests:** the 14 `[WaveOverhangs]` test cases in `tests/libslic3r/test_wave_overhangs.cpp` pass
  (path reconnection, corner detection, coverage of a cantilever, holes, tiny islands, determinism, iteration
  cap, corner taper, far-from-origin coordinates, painted zones), and the full `libslic3r` (1688 cases) and
  `fff_print` (649 cases) suites still pass.
- **Off means unchanged:** with `wave_overhangs` off (the default), the P1S and P2S parity cases (20 mm cube,
  45° overhang ramp, square tube) slice to G-code identical to the build before the port, apart from the
  "generated by" line and the new settings' own lines in the config dump.
- **On, smoke test:** a 10 mm pillar with a 15 mm × 20 mm shelf at 10 mm height, sliced with the P1S PLA presets.
  Wave paths appear only on the first shelf layer (z 10.2), the shelf underside is not bridged, and layers
  below and above are unaffected.

Still to do: real test prints on the P1S and P2S (see "Testing" above). The fork's default wave speed and flow
are kept as they are until those prints show whether they need tuning for Bambu printers.
