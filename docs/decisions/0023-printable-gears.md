<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0023 — Printable gears and gearboxes

**Status:** Engine on branch `duo1/gears` (Duo 1). A plain **Gears and gearboxes** window
(`src/slic3r/GUI/Slyce/GearDialog.{hpp,cpp}`, top menu) lets the owner try it now; the final panels are
Duo 2's, as with [0021](0021-cad-for-3d-printing.md).

## Goal (owner, 2026-12-06)

- **Gears that are easy to design for printing.** Two ways to make a pair:
  - set the tooth counts and see what you get;
  - or skip the maths: give a ratio, pick the two centres, and get a pair that meshes exactly at that distance.
- **A gearbox generator.** Give a ratio and a motor, and get the gears plus an enclosure that fits them, ready
  to print. The owner's case: a small custom electric motor driving a model through a reduction. The motor
  shaft is smooth and pressed into the gear, so it is not a LEGO cross axle.
- **A torque estimate,** in N·m, that the physics page can show.
- **Gears that go into other prints.** Each gear can also be a 2D outline for the Design workspace, so it can
  be joined to or cut into the user's own parts.

## Sources

| Topic | Source | What is used |
| --- | --- | --- |
| Involute geometry, profile shift, undercut | KHK, "Addendum modification and undercut" (khkgears.us/media/1284); standard involute relations (inv α = tan α − α) | tooth outline, the smallest shift that avoids undercut, x_min = 1 − z·sin²α/2 (≈ 17 teeth at 20°) |
| Basic rack | ISO 53 profile values as given in KHK's tables: α = 20°, addendum 1·m, dedendum 1.25·m | default profile |
| Tooth bending | Lewis (1892), as taught in machine-design texts (e.g. NPTEL 112106137, "2_7") | σ = F_t / (b·m·Y). Y is **computed from the generated tooth** (the Lewis parabola: the root section that minimises t²/(6·l·m)), not read from a table, so no remembered table values are used. Check: the usual Y for 20 teeth is about 0.32 (EES, fchartsoftware.com, a fit to Shigley's table gives 0.3192). A Python model of the same hob simulation gave 0.212 / 0.261 / 0.282 / 0.325 / 0.364 / 0.399 for 12 / 17 / 20 / 30 / 50 / 100 teeth: about 12% below the usual table, so the break estimate errs low. The test accepts 0.8–1.1 × 0.3192 for 20 teeth. |
| Strength of printed PLA | Bambu PLA Basic TDS: bending strength 76 ± 3 MPa (X-Y), 68 ± 2 MPa (Z). Bambu PLA Tough+ TDS V3.0: 65 ± 1 MPa (X-Y), 54 ± 4 MPa (Z). | gears print flat, so teeth bend in X-Y; the break estimate uses the X-Y value of the chosen filament |
| How printed gears fail | Dennig, Zumofen, Kirchheim, "Feasibility Investigation of Gears Manufactured by Fused Filament Fabrication" (ZHAW, 2020, digitalcollection.zhaw.ch/handle/11475/20460) | PLA gears failed by **heat** (low melting temperature), while ABS and PA failed by tooth-root fracture. So the bending number is a short-load break estimate, not a life rating. |
| Clearances | community guides (Sovol, How To Mechatronics, igus) give 0.1–0.2 mm per flank; igus models external teeth at nominal size | default backlash 0.15 mm per gear at the pitch circle, adjustable |
| Shaft fits | 0021's fit setting (press/snug/slip/free ≈ 0.1/0.15/0.2/0.3 mm) | bores and bearing holes use it |

All code is written for Slyce from these relations. No gear code was copied. The BOSL2 (BSD-2) and OpenSCAD
MCAD generators exist but were not used.

## Decision

**Spur gears (`src/libslic3r/Gears.{hpp,cpp}`)**
- Inputs: module, teeth, pressure angle (20°), profile shift, backlash, face width, and style: spur, helical
  or herringbone. Herringbone is the default for printing because it centres itself axially and runs quieter.
- Undercut: below about 17 teeth the shift is raised to x_min automatically.
- Tooth outline: generated the way a hob cuts it. An ISO 53 rack cutter with a 0.38·m tip radius rolls along the
  pitch circle and is subtracted from the blank, so the involute, root fillet and any undercut are the real
  ones. A first try with a radial flank below the base circle gave teeth about 25% too weak at the root, so it
  was dropped. The tip is cut back if the tooth would come to a point.
- A pair with shifts x1 and x2 runs at the working pressure angle and centre distance from
  inv αw = 2·tan α·(x1+x2)/(z1+z2) + inv α.
- **Ratio plus centres:** for each module tried and each pair of tooth counts whose ratio is close, the total
  shift that lands the pair on exactly the chosen distance is solved. Options are kept only when that shift is
  within −0.5…+1.0 and neither gear undercuts. They are ranked by ratio error, then by larger module, which
  makes stronger teeth.
- Bores: round, which is the default for a smooth press-fit shaft; D-flat; or cross axle. All are sized with
  the 0021 fit. Optional crush ribs make the squeeze fit forgiving.
- Output: the 2D outline (for the Design workspace) and a closed mesh (for the plate).

**Gearbox (`src/libslic3r/Gearbox.{hpp,cpp}`)**
- Inputs: target ratio, motor (stall torque and no-load speed, typed in by the user), motor and output shaft
  diameters, module, face width, the most ratio per stage (default 5), and filament bending strength.
- Stages: the fewest that keep each stage at or under the limit. Tooth counts are picked stage by stage so
  that the product hits the target closely.
- Layout: one stage per layer. Each middle shaft carries one printed part, a big gear fused to the next
  pinion. Shafts are placed in the plane so that no gear touches another shaft's hub. The angle is searched,
  and a straight line is tried first.
- Optional grid snapping: centres land on a chosen grid, for example 8 mm to match LEGO Technic holes. Profile
  shift absorbs the difference.
- Enclosure: a base (floor, walls and a flange with mounting holes) and a lid with a locating lip. Every shaft
  gets a bearing hole (free fit) in floor and lid. The motor side has a pilot hole and optional screw holes.
  Everything is made from extruded 2D shapes, so no mesh booleans are needed.
- Parts are laid out flat for printing.

**Torque report (for the physics page)**
- Motor: a linear DC torque–speed line through stall torque and no-load speed.
- Output torque = motor torque × ratio × η^stages. η = 0.9 per printed spur stage is a **Slyce default, not a
  sourced value**, and the user can change it.
- For each gear, the tooth force at the Lewis limit (σ = filament X-Y bending strength) becomes a torque at
  the output. The smallest of these is the **break estimate**.
- The report gives: output speed, output torque at stall and at peak power (half speed), the break estimate,
  which gear breaks first, and a safety factor = break ÷ stall output.
- It says plainly that PLA gears tend to fail by heat in continuous running, so the safety factor is for
  short loads.

## Not covered yet

- Bevel, worm, rack, planetary and internal gears.
- Lofting the herringbone twist into the CAD kernel. The mesh is twisted; the CAD outline is flat.
- Hub and shaft strength: torsion of the shaft and of the press fit are not checked.
- Calibration: η, the fit values and the PLA numbers come from datasheets and guides, not from the owner's
  prints. A printed test gearbox measured with a lever and a scale would replace them.

## For Duo 2 (panels)

The stopgap window shows what each panel needs: the pair page (teeth or ratio + centres, options list,
strength), the gearbox page (motor, shafts, grid) and the torque estimate. Replace or restyle it freely.

- **Gear** command in the Design workspace:
  - teeth mode: `make_pair(pinion, gear)`;
  - ratio-and-centres mode: the user picks two points, then `pairs_for_ratio_and_center` returns ranked
    options to choose from.
  - `gear_section` is the sketch profile; `gear_mesh` is the body.
- **Gearbox** wizard: fill a `GearboxRequest` and call `design_gearbox`.
  - Each `GearboxPart` has a print-ready mesh and an `assembled` transform for the exploded or assembled
    preview.
  - On failure, `GearboxProblem` says why: no tooth combination, no layout, or the shaft is too big for the
    pinion.
- **Physics page:** show `TorqueReport`, which carries output speed, stall torque, torque at peak power, the
  break estimate, the weakest stage and the safety factor. Show it next to the note that PLA gears running for
  long fail by heat.
