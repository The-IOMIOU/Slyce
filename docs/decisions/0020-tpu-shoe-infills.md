<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0020 — Infill for TPU and shoes

**Status:** Auxetic infill implemented on branch `duo1/papercut-brim` (2026-12-05, Duo 1). The other
items are planned. Nothing is test-printed yet.

## Goal

The owner asked for more infill types, especially for TPU and for shoes. He plans to print shoes, and
wants to compare how different patterns compress.

## What exists

- **Slyce's engine already has 26 sparse patterns.** Those relevant to soft parts are gyroid, honeycomb,
  3D honeycomb, lateral honeycomb, lateral lattice, TPMS-D (Schwarz diamond), TPMS-FK (Fischer–Koch) and
  cross hatch. Gyroid and the TPMS patterns already vary density with depth (adaptive infill).
- **Research on footwear:**
  - **Gyroid** is the usual choice for TPU midsoles: nearly isotropic and evenly flexible. A footwear
    study used it at 30–50 % density and compared TPU, eTPU and PEBA
    ([iScience / PMC13186003](https://pmc.ncbi.nlm.nih.gov/articles/PMC13186003/)).
  - **For insoles, honeycomb was stiffest and gyroid softest** of five patterns tested, and at 20 %
    density neither reduced plantar pressure significantly
    ([Applied Sciences 15, 3916](https://doi.org/10.3390/app15073916)). Density and pattern must
    therefore be tuned together, and stiffness can be chosen per zone.
  - **Grading density across the sole** (in-plane, by zone) improves cushioning
    ([arXiv 2401.06940](https://arxiv.org/pdf/2401.06940)).
  - **TPU honeycomb against gyroid lattices**: the print direction matters, and more work is needed
    ([PMC8433625](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC8433625/)).
  - **Auxetic (re-entrant) structures** are well studied for energy absorption, but no study found here
    tests them in TPU midsoles. They are offered as an experiment, not as a proven choice.

## Decision

1. **Auxetic infill** (`auxetic`): a re-entrant "bow-tie" honeycomb, identical in every layer, so it forms
   vertical cell walls. The cell has 30° inclined struts and vertical struts twice their length, sized to
   the requested density. Pressed from the side the cells fold inward instead of bulging, which spreads a
   load. In `src/libslic3r/Fill/FillAuxetic.*`. The tests check:
   - the density;
   - the bow-tie geometry;
   - the share of a 60 mm square it covers.
2. **Planned: Schwarz-P (primitive) TPMS**, written like the existing TPMS-D/FK, as a third TPMS family:
   soft, open cells.
3. **Planned: zone grading for soles.** Heel, arch and forefoot densities set on one model, from the
   infill modifiers the engine already has, presented as a preset in the new UI.
4. **Planned: compression comparison** in Simulate ([0004](0004-fea-solver.md)). It squeezes one sample
   per pattern and density and plots force against compression, so patterns are compared by numbers,
   not guesses.

## Not decided

Which patterns become the TPU defaults. That waits for test prints, and for the compression simulation.
