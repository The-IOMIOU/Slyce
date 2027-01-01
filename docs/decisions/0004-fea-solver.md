<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0004 — Stress simulation: solver and mesher

**Status:** Accepted (2026-11-15). The solver and mesher for stiff parts exist as a library (`src/fea`, see
"What exists" below); nothing in the app uses them yet.

## Requirements

- **Built into the app.** The owner's requirement: Slyce is all-in-one, so the solver and mesher
  are compiled into Slyce and run in-process. No external solver executable.
- Linear static stress for point and distributed loads, thermal, internal gas pressure; impact
  (transient); orthotropic material for printed parts; safety-factor heatmap; analytic validation in CI.
- Licence compatible with AGPL-3.0 **for linking**.

### Added 2026-12-05: flexible parts and printed structure (owner's shoe use case)

The owner plans to print shoes and wants to see them deform under body weight, and to compare infill
patterns and densities by how they compress. That needs more than linear small-strain stress:

- **Flexible materials (TPU and similar).** Large deformation and a nonlinear (hyperelastic) material
  model, not linear elasticity, which is only valid for small strains. Material curves must come from
  published tests or from the owner's own measurements, never made up.
- **The printed structure, not a solid block.** Compression of a midsole depends on the infill pattern,
  density, walls and top/bottom layers. Two levels:
  1. *Pattern library:* simulate a small representative cell of each infill pattern at each density once,
     get its effective stiffness and its compression curve, and use those in the whole-part model. Fast
     enough to compare many patterns interactively.
  2. *Detailed:* mesh the actual sliced geometry (walls plus infill paths) of a region and simulate it
     directly, for checking a chosen design. Slow; size limits to be measured.
- **Loads and contact.** Weight applied through the footbed (user-entered force, optionally a pressure
  map), the sole resting on a rigid floor (one-sided contact), in standing and push-off poses.
- **Results.** Animated deformation (true scale and exaggerated), strain and stress colour maps, a
  force-vs-compression curve per design, and side-by-side comparison of patterns and densities.
- **Versatility.** Materials, loads, supports and result views are user-editable and saved with the
  project; new material models and load cases plug in like other Slyce techniques.
- **Validation.** Before results are shown as numbers: compare with published compression data for printed
  TPU lattices, and with the owner's own test prints (printed blocks of each pattern loaded with known
  weights).

### Added 2026-12-05: failure, shown as failure (owner)

Colour maps are not the goal. The owner wants to see **what breaks, where, and how**: the part cracking,
layers peeling apart, a wall buckling or a lattice collapsing under compression, a hit snapping a clip,
shown as the broken result, so a design can be reinforced and tested again in a loop.

- **Progressive failure, not a single stress check.** Load is raised step by step; where the material's
  limit is reached it is damaged or separated, the load redistributes, and the next weakest point goes,
  until the part fails. The result is the sequence: first crack, how it grows, final break.
- **Printed-part failure modes, each with its own criterion:** splitting between layers (usually the
  weakest direction of an FDM part), cracking across lines, wall and lattice buckling, crushing and
  densification of infill, permanent squash of flexible parts.
- **Loads:** steady weight, repeated loading (to be scoped), and hits/drops as a time-dependent impact
  rather than only the equivalent static estimate below.
- **Failure playback in real time and slow motion (owner, 2026-12-05):** the failure plays as an animation at
  its true speed (a burst lasts milliseconds, so real time is honestly a blink), and slowed down 10×, 100× or
  frame by frame, with a timeline you can scrub and the load shown at each moment.
- **Showing it:** the deformed and broken geometry itself (cracks opening, pieces separating, layers
  delaminating), playable as an animation with a load slider, plus "fails at about N newtons" and
  which feature failed first.
- **Fix-and-retest loop:** from a failure, suggest or apply reinforcement (more walls or infill locally,
  a different pattern, re-orientation so layers are not split, added material), then re-run and compare
  before/after. This is the link to strengthening ([0010](0010-strengthening-and-ai.md)).
- **Driven by the actual toolpaths.** Material directions come from the slice, not from a whole-part
  average: each layer's line directions (wall lines following the outline, infill and top/bottom raster
  angles), where layers meet, seams, and the part's orientation on the bed. Rotating the part or changing
  the infill angle changes the predicted break, as it would in a real print.
- **Several possible failures, not one answer.** Show the likely ways a part can fail, ranked: for
  example "splits between layers at the hinge at about X N; if layer bonding is good, the wall buckles
  first at about Y N". The ranking comes from varying the uncertain inputs (the ± spread in the data
  sheets, the owner's own test scatter, load direction and placement) and seeing which failure appears
  first and how often. Each scenario can be played and compared.
- **Honesty:** failure prediction is far less certain than stiffness. Results are labelled as estimates
  until checked against the owner's physical tests (printed coupons and parts broken on purpose).

### Added 2026-12-05: pressure, blasts and drops (owner)

Tests are set up by clicking on the model, the way the owner described it: pick a test, click where it
acts, set the strength, run. The three below join weight, squeeze and hit.

- **Internal pressure until burst.** Slyce finds sealed chambers from the slice (cavities closed by
  walls and top/bottom layers) and pressurises one (in psi, bar or kPa), ramping up until something
  gives. Shows where it splits (usually between layers, as hoop stress pulls layers apart), the burst
  pressure for each ranked scenario, and how much margin a chosen working pressure has.
  - *Leaks come before bursts in FDM:* gaps between lines and layers let gas through. Slyce flags thin
    or single-line walls, seams and gaps from the toolpaths as likely leak paths, and says when a part
    would probably leak rather than hold pressure.
  - Validation: the thin-walled cylinder case already in the CI plan, then the owner's own printed
    chambers pumped up until they fail.
- **Vented chambers (one or a few openings): covers, nozzles, mini air or water rockets.** Slyce finds the
  chamber and its openings from the slice (or the user clicks the outlet). The gas source is entered as a
  supply: a starting pressure (a charged bottle or chamber), a flow rate (a compressor or CO2 cartridge),
  or water plus air for a water rocket.
  - *Model:* the standard lumped ("0D") chamber model from gas dynamics: gas in, gas out through the
    opening (choked once the pressure ratio is high enough), giving pressure over time. Cheap and
    textbook-checkable, so it runs in seconds.
  - *Results:* the pressure curve and its peak (fed to the burst check above, so a nozzle that is too
    small shows up as a split chamber), the jet's push (thrust) over time, and what that push does: a
    cover lifting or flapping, a part being shoved, or a mini rocket's straight-up flight height, using
    the printed weight from the slice.
  - *Scope:* compressed gas (air, CO2) and water only. Burning propellants or anything explosive are not
    modelled.
  - *Safety note shown with every pressure result:* printed parts can fail suddenly and throw pieces;
    test real parts with water (which stores far less energy than air), from behind a shield, never by
    hand.
- **Pressure emitters (one object for all of the above and the blast below).** A gas source placed in
  the scene like a Blender force field, with a gizmo to move, scale and aim it, but feeding the
  physical models instead of a visual effect. Several can be placed; each is saved with the project
  and as reusable presets.
  - *Form:* point/ball (radiates in all directions), jet/cone (aimed), flat face (pushes one side),
    or "fill" (pressurises the chamber it is clicked inside).
  - *Size* of the form, *pressure* (psi, bar, kPa), and *gas amount* (a volume at that pressure, or
    unlimited supply).
  - *Over time:* ramp up until something breaks (reports the pressure at failure), a pulse of set length
    (for example 1 s, adjustable down to milliseconds), steady, or a custom curve drawn as keyframes.
  - What it feeds: the sealed-chamber burst check, the vented-chamber gas model, and the pressure pulse
    and moving-parts steps below.
- **Blast ("click to pop") tool.** Click a point, inside a chamber or outside the part, to release a
  sudden burst of pressure. In steps, each useful on its own:
  1. *Pressure pulse:* a pressure wave from the point that loads every surface it reaches, strongest
     close to the point and fading with distance and time. Cheap; shows what cracks, bends or pops.
  2. *Moving parts:* loose parts of an assembly (lids, caps, snap-fits, hinged flaps) are pushed by the
     pulse and collide with each other, so a lid can be blown off or a joint pried open.
  3. *Real gas flow:* modelling the expanding gas itself flowing through gaps and openings (coupled
     fluid and structure) is a separate, much heavier research item, not promised.
- **Drop tests.** Drop height and the floor (concrete, wood, carpet as stiffness presets), mass taken from
  the slice (Slyce knows each part's real printed weight, infill included) plus any added contents.
  - Several drop orientations are run automatically (flat, on each corner and edge), and the worst ones
    are ranked, like other scenarios.
  - Light parts usually come out fine and Slyce says so; heavy ones show dents, crushed corners,
    cracked edges, snap-fits releasing, and scuffs, shown as surface marks where contact was hardest.
  - Needs a time-dependent (explicit dynamics) solve, shared with hits.

### Added 2026-12-05: failure report and safe rating (owner)

Every test that ends in failure produces a report of the state just before it:

- **The load at failure, in the test's own units:** pressure (psi, bar), force (N, kgf), drop height and
  impact speed, hit energy.
- **Energy:** stored energy in joules (compressed gas: the energy it releases expanding to room pressure;
  drops: mass × g × height; hits: ½ m v²), with an everyday comparison (for example "like dropping 1 kg
  from 2 m") so the number means something.
- **The part's state:** the highest stress and strain and where they were, deformation, the feature and
  failure mode that went first (layer split, crack, buckle), time to failure for time-based tests, and
  which data was used (data sheet or the owner's calibration).
- **Across scenarios:** the range of failure values from the ranked scenarios, not just one number.

**Safe rating.** A recommended limit to stay under, shown with the report and on the model:

- Based on the **low end** of the scenario range (the plausible worst case), not the average, divided by
  a safety factor shown next to it.
- **Separate ratings for short-term, sustained and repeated loads**, because printed plastics creep under
  a constant load and weaken under repeated loads well below their one-off breaking point. PLA in
  particular creeps.
- Default safety factors per kind of test (higher for pressure, where failure throws pieces) are taken
  from published engineering practice and named with their source; to be researched before shipping, not
  invented. The user can change them.
- Ratings are labelled "estimate" until the material has been calibrated with the owner's own test
  prints, and say so plainly in the UI.

### Added 2026-12-05: rounding out the tool (proposed by Claude, owner agreed in principle)

- **Ready-made test presets**, click-on like the emitters: stand on it (kg), hang a weight, squeeze, step
  and push off, sit on it, hot car (temperature), dishwasher, drop from height, throw against a wall,
  open/close a hinge or snap-fit N times. Each is a starting point with editable numbers, so nobody has
  to think in boundary conditions to get an answer.
- **Heat as a real factor.** Strength and stiffness fall with temperature, and each plastic softens
  around its glass transition (PLA around the temperature of a car in summer). Tests can run at a set
  temperature, and the safe rating says up to what temperature it holds.
- **Living hinges and snap-fits:** how many open/close cycles before cracking, and how hard a snap-fit
  is to close and to release.
- **Printing problems, predicted before printing:** warping and corner lift from shrinkage as layers
  cool, and which parts will need a brim or raft (with a one-click fix: turn on raft + brim mode,
  [0014](0014-raft-brim-mode.md)); thin features that may break during printing or removal.
- **Fit check for assemblies:** clearances and press fits between printed parts, given the printer's
  real accuracy, so moving parts move and press fits hold.
- **Lighter for the same strength:** after a test, suggest less filament where the part is barely loaded
  and more where it fails, with the weight and print time saved shown next to the new rating (feeds
  [0010](0010-strengthening-and-ai.md)).
- **Report export:** a shareable page or PDF with the test setup, failure report, ratings and the data
  used, to keep with a design or send to someone.

### Speed modes

Every run says which mode it used:

- **Preview** (seconds): coarse model, averaged infill from the pattern library; updates as settings change.
- **Standard** (minutes): finer model, layer directions and walls included; the default for reports.
- **Detailed** (can run overnight, in the background): the actual sliced lines of the region that fails,
  for confirming a final design.

### Build order (each step useful on its own)

1. Stiff parts: filament materials with in-layer and between-layer strength, layer direction, weight and
   bending, where it is weakest, basic report.
2. Flexible parts and compression, and the infill pattern library (shoes).
3. Progressive breaking with ranked scenarios, failure report and safe ratings.
4. Pressure: emitters, sealed and vented chambers, leak paths.
5. Time-based: drops, hits, pulses and moving parts.
6. Heat, repeated loads (hinges, snap-fits), printing-problem prediction, fit check.
7. The reinforce, lighten and retest loop with the AI helper.

Methods to research before choosing (not decided): element erosion/deletion, continuum damage models,
cohesive interfaces between layers, phase-field fracture; explicit dynamics for impacts; buckling
analysis. Each is checked against MFEM's capabilities and licences of any extra library.

To check during implementation (not assumed): MFEM's nonlinear hyperelastic integrators and whether they
fit these cases; how to handle contact with the floor in MFEM (penalty or a contact library, with its
licence checked); solve times for the detailed level on desktop hardware.

## Candidates

| | Licence (checked in each repo) | Linkable into AGPL-3.0? | Notes |
| --- | --- | --- | --- |
| [CalculiX ccx](https://github.com/Dhondtguido/CalculiX) | GPL-2.0-only (source headers: "version 2", no "or later") | **No** | Rejected: cannot be linked, and the owner does not want an external process. |
| [MFEM](https://github.com/mfem/mfem) | BSD-3-Clause | Yes | C++ finite-element library from LLNL. Serial build has no mandatory dependencies. Linear elasticity, diffusion (thermal) and time-dependent examples ship with it. |
| [deal.II](https://github.com/dealii/dealii) | LGPL-2.1-or-later (repo `LICENSE.md`) | Yes | Very capable; heavier build (Boost, TBB, optional PETSc/Trilinos). |
| [libMesh](https://github.com/libMesh/libmesh) | LGPL-2.1 | Yes | Capable; heavier build. |
| [FEniCSx / DOLFINx](https://github.com/FEniCS/dolfinx) | LGPL-3.0 | Yes | Python + PETSc + MPI runtime: too heavy to embed. |
| [CGAL Mesh_3](https://github.com/CGAL/cgal) | GPL-3.0-or-later (`Mesh_3/package_info/Mesh_3/license.txt`) | Yes | Tetrahedral meshing of a closed triangle mesh. **CGAL 6.2.1 is already a Slyce dependency** (`deps/CGAL`). |
| [Gmsh](https://gmsh.info/) | GPL-2.0-or-later + exception | Yes (as GPL-3) | Good mesher, but a new dependency where CGAL already covers the need. |
| Eigen | MPL-2.0 | Yes | Already a dependency; sparse direct/iterative solvers as a fallback. |

## Decision

- **Mesher: CGAL Mesh_3** (already linked; no new dependency).
- **Solver: MFEM**, built serial (no MPI) as a new entry in `deps/`, the same way the other
  dependencies are built.
- Everything runs in-process on a worker thread with progress and cancel, like slicing does.

## What exists (`src/fea`)

The first half of build step 1: a closed surface goes in, movement, stress and the weakest point come out.

- `Material`: the same within a layer, different across layers, with the layers stacked in any direction. It
  holds no numbers of its own; real filament data is the other half of step 1.
- `Mesher`: CGAL Mesh_3, keeping sharp edges. Open or self-crossing surfaces are refused, not guessed at.
- `Solver`: MFEM, quadratic tetrahedra, with supports, forces, gas pressure, own weight and uniform heating. MFEM has no
  integrator for layered materials, so `StiffnessIntegrator` is ours. A set-up in which the part can still
  move freely is refused.
- **What breaks first:** tension within the layer plane, or layers coming apart (tension across them combined with
  sliding, sum of squares). Sliding needs a shear strength between layers, which data sheets rarely give;
  without it the result says sliding was not checked. Crushing and buckling are not covered.
- **Sharp inner corners:** computed stress there keeps rising as the mesh gets finer (on an L-bracket the safety
  factor went 13.1, 12.0, 10.8 at 4, 2.5 and 1.7 mm). The place is right, the number is not; ratings need a
  rule for this before they are shown.
- MFEM is optional for now: without it in the dependency tree the library and its tests are left out.

Solve time, measured 2027-01-01 on the owner's PC (Release, one thread). The number of iterations stays at about 15
to 20 at every size, because a coarse version of the part is solved exactly as a guide (`TwoLevel`). Factoring that
coarse version dominates on large parts, and cannot be canceled while it runs.

| Unknowns | Solve |
| --- | --- |
| 20 thousand | 0.2 s |
| 83 thousand | 2 s |
| 322 thousand | 36 s |
| 619 thousand | 3 min |

## Known work and unknowns (not guessed)

- Large parts: a faster coarse solve (better ordering, or algebraic multigrid) if the times above turn out too slow.
- Impact: start with an equivalent static load (energy method) clearly labelled as an estimate;
  a transient solve is a later step.
- Internal gas pressure: a pressure traction on the inner surfaces of enclosed cavities. Detecting
  sealed cavities from the sliced geometry (infill + walls) is its own research item.

## Validation plan (CI)

Closed-form cases, each with a stated tolerance, all in `tests/fea`:
1. Cantilever, end point load: tip deflection `δ = F L³ / (3 E I)`, root stress `σ = F L c / I`.
2. Thin-walled cylinder under internal pressure: hoop `σ = p r / t`, axial `σ = p r / (2 t)`.
3. Thick sphere under pressure (Lamé).
4. Bar with fixed ends under uniform heating: `σ = E α ΔT`.
5. Orthotropic block under uniaxial load in each material axis: strains match the compliance matrix.

## Material data

### Properties come from the filament (owner, 2026-12-05)

The simulation picks the material from the filament preset in use, with no manual entry needed: each
filament on each part (and per AMS slot for multi-material) brings its stiffness, strength in-layer and
between layers, elongation, and for flexible filaments its compression curve.

- **Bambu filaments:** values from Bambu's own Technical Data Sheets, matched through the preset's Bambu
  filament id (Slyce already maps its presets to Bambu's `GF…` ids, see [0011](0011-bambu-presets.md)).
  The sheets give in-layer (X-Y) and between-layer (Z) values. Example checked 2026-12-05: Bambu PLA
  Tough+ sheet V3.0 lists tensile strength 34.9 ± 1 MPa X-Y and 20.9 ± 1 MPa Z, X-Y elongation at
  break 9.4 ± 2.3 % (as reported by [All3DP](https://all3dp.com/4/bambu-labs-new-pla-tough-has-3x-the-impact-strength-of-abs-but-theres-a-catch/)
  from the sheet). The older PLA Tough sheet has different values, so each entry records which sheet and
  version it came from. Numbers are entered from the sheets with a source link, not the PDFs themselves.
- **Other brands and generic types (PLA, PETG, ABS, ASA, TPU 95A/85A, PA, PC, CF blends):** the maker's
  data sheet where one exists, otherwise a generic entry per type from published tests, labelled generic.
- **The owner's own numbers win:** any value can be overridden per filament, and results from the owner's
  test prints (broken coupons, compression blocks) can be entered as a calibrated material.
- **What a data sheet does not cover:** sheets are measured on the maker's own standard samples and
  settings. Layer height, temperature, cooling and infill change the real strength; how far Slyce adjusts
  for print settings, and how, is a research item, and results say which data they used.

### Published research to read

Orthotropic properties for FDM parts must be traced to published measurements before any number
ships. Sources to read first:
- Li, Xu, Fang et al., orthotropic interlayer bonding of FDM PLA,
  [UTS repository PDF](https://opus.lib.uts.edu.au/bitstream/10453/186075/2/1-s2.0-S026382312400243X-main.pdf).
- Desktop FDM PLA Z-strength study, [PMC6414919](https://pmc.ncbi.nlm.nih.gov/articles/PMC6414919).
- Orthotropic elastic characterisation of FDM PLA via multi-axial testing,
  [Biopolymer Applications Journal](https://univ-bejaia.dz/revue/baj/article/view/839).
