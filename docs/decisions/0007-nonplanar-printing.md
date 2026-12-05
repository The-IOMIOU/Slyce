<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0007 — Non-planar printing (research record)

**Status:** Research started. No implementation yet. Nothing here claims to work.

## Prior work found so far

| Work | What it does | Code | Licence |
| --- | --- | --- | --- |
| Etienne, Ray, Panozzo et al., *CurviSlicer: Slightly curved slicing for 3-axis printers*, ACM TOG 2019 ([HAL](https://hal-univ-tlse3.archives-ouvertes.fr/INRIA/hal-02120033v1)) | Optimises a volumetric deformation so planar slicing of the deformed part yields slightly curved layers on a normal 3-axis printer; respects nozzle-angle and layer-thickness bounds. | [mfx-inria/curvislicer](https://github.com/mfx-inria/curvislicer) | AGPL-3.0 |
| Ahlers, Wasserfall, Hendrich, Zhang, *3D Printing of Nonplanar Layers for Smooth Surface Generation*, CASE 2019 ([PDF](https://tams-www.informatik.uni-hamburg.de/publications/2019/case_ahlers_2019.pdf)) | Planar core + non-planar top surfaces, with a max-slope limit from the print-head geometry. | Slic3r fork, `nonplanar` branch, [Zip-o-mat/Slic3r](https://github.com/Zip-o-mat/Slic3r) (GPL-3.0 per the project page) | GPL-3.0 |
| Joshua Bird, *S4 Slicer* | Generic non-planar slicer: deforms the model, slices, and un-deforms toolpaths; targets rotary-axis printers. | [jyjblrd/S4_Slicer](https://github.com/jyjblrd/S4_Slicer) | GPL-3.0 |
| Conical slicing (rotating/tilted nozzle work, xyzdims) | Slices on cones instead of planes. | [xyzdims overview](https://xyzdims.com/tag/non-planar-slicing/) | to check |
| Community overview | Index of projects and papers | [3D-Printing-Discord wiki](https://github.com/3D-Printing-Discord/wiki/wiki/Non-Planar-Printing) | — |

Note: a [Fabbaloo article](https://www.fabbaloo.com/2019/09/possible-patent-infringement-by-non-planar-slic3r-development)
raised a possible patent issue around non-planar slicing. Unverified; to be checked before release.

## Direction (to be confirmed by the research)

- Technique **plugins** behind one interface: `prepare(model, printer_kinematics) → layer surfaces`,
  `toolpaths(surfaces) → paths with per-point Z and extrusion`. Planar is the default plugin and
  must leave existing output byte-identical.
- First candidate: the Ahlers approach (planar body + non-planar top skins limited by max slope),
  because it runs on stock 3-axis Bambu printers. CurviSlicer is the second (more general, needs
  an optimiser).
- Safety checks: nozzle/fan-shroud/gantry collision model per printer (max slope and max
  non-planar height), extrusion scaled by local layer height, and toolpath simulation before any
  print.
- Every claim of "works" requires documented test prints in `docs/nonplanar/`.

## Open questions

- Bambu nozzle/shroud geometry for the max-slope limit: no published numbers found yet; may need
  measuring.
- Whether Bambu firmware accepts the required Z moves within extrusion moves at useful speeds
  (expected yes for G-code `G1` with Z, but must be tested).

## Owner requirements (2026-12-05)

The owner plans a working session on non-planar printing and has ideas to bring; these are the fixed
points so far.

- **Feasibility check built into the app.** A non-planar path can be impossible to print on a given
  machine even when the slicer can generate it. Before a non-planar slice is accepted, Slyce checks it
  against the printer and says clearly what fails and where, instead of producing G-code that crashes.
  Candidate checks, to be confirmed in research: nozzle, heater block and fan duct clearance against
  already-printed material (the head's real shape per printer model, not a single angle); maximum slope
  per path; gantry and part-cooling duct clearance at the path's height; the printer's Z speed and
  acceleration limits; and whether the part still adheres and cools as expected.
- **A print style among others.** Non-planar is one of several printing styles chosen from the menu
  (with standard, fuzzy skin, vase, ironing and future ones), each with its full settings exposed, not
  hidden.

## The owner's approach: banded non-planar layers (2026-12-05)

On a sloped surface the layers follow the slope (diagonal slope, diagonal layers), but only as far as the
toolhead can go without hitting the print. Instead of one tall non-planar pass, the slope is printed in
**bands**: build the planar body up by a band height, print that band of the slope with layers that follow
it, continue the planar body, print the next band, and so on. Slyce detects the slopes and works out the
band height automatically from the toolhead's real shape. A 4-axis printer avoids the problem by tilting;
this keeps a normal 3-axis printer (P1S, P2S) and stays inside its clearance.

### Limits taken from Bambu's own presets (checked 2026-12-05)

- **Band height.** `nozzle_height` is 4.2 mm for both the P1S and P2S 0.4 mm presets: the nozzle tip sits
  4.2 mm below the rest of the toolhead (Slyce already uses it this way for sequential printing,
  `Print.cpp`). When a band is printed next to the planar body already built to the band's top, the body is
  within the head's footprint, so a band can be at most about that tall, less a safety margin: roughly
  3–4 mm, not 10 mm. To be confirmed by measuring the real head.
- **Steepest slope.** Near the tip, the nozzle's own cone is the obstacle: a slope steeper than the cone's
  side cannot be followed. The cone angle of the Bambu nozzle is not in the presets; it has to be measured
  or taken from a published model.
- **Speed.** `machine_max_speed_z` is 20 mm/s and `machine_max_acceleration_z` 500 mm/s² on both printers,
  and Z moves the bed. Along a slope of angle a the print speed is capped at 20 / sin(a) mm/s (about
  23 mm/s at 60°), so non-planar bands print much slower than planar walls.
- **Asymmetric head.** The part-cooling duct and fan sit on one side; clearance differs by direction, so the
  check uses the head's real outline, not a circle.

### Plan

1. Measure the P1S/P2S head: confirm the 4.2 mm, the nozzle cone, and the outline of the heater block,
   sock, duct and fan (owner's calipers, or an official model if Bambu publishes one).
2. **Feasibility analysis first, no G-code:** colour the model where slopes can follow the surface and show
   the band height per slope, so it is clear what is possible before anything is printed.
3. Generate banded non-planar layers for the outer skin of sloped surfaces first (the interior stays planar),
   with layer thickness varying smoothly so each band meets the planar body.
4. Collision check on the finished G-code: sweep the head's shape along every move against what is already
   printed; nothing is sent to the printer if any move would hit.
5. Test prints on the P1S of wedges at 5°, 10°, 15° and 20° (see the head measurements below).

CurviSlicer (AGPL-3.0, listed above) already solves "slightly curved layers within nozzle limits" and may
supply the layer-thickness optimisation for step 3; to be checked against this banded scheme.

### Head measured from a photo (2026-12-05)

The owner found a straight-on front photo of a Bambu toolhead with its front cover off (1200 × 800 px) through a
web image search. Its source and the exact printer are unknown, and the photo is not kept in the repository.
Sizes were read from it by ratio instead of with calipers.

- **Scale.** Two independent references on the X-axis belts agree. The tooth spacing, found with a
  spectrum of the belt texture on both belts, left and right of the head, is 12.45 px. GT2 belts have a
  2 mm pitch, so the scale is 6.22 px/mm at the belt. The belt is 38.5 px tall, which is 6.2 mm at that
  scale: a 6 mm belt, as the owner said. Bambu lists the P2S belts as 7 mm wide, so this is not a P2S head.
- **Perspective.** The hotend sits in front of the belts, so it looks larger than it is. Lengths below may
  read up to about 10 % high. Angles are ratios of lengths at the same depth and are not affected.

| Measured (front view, X direction) | px | mm |
|---|---|---|
| Nozzle visible below the sock | 14.5 | 2.3 |
| Nozzle tip to the sock's flat bottom face | 16 | 2.6 |
| Half-width of the sock's bottom face, from the nozzle axis | 33–35 | 5.3–5.6 |
| Sock, full width | 90 | 14.5 |
| Nozzle tip to the heatsink's bottom | 154 | 25 |
| Nozzle width where it leaves the sock | 12 | 1.9 |

**Findings**

- **The silicone sock, not the nozzle cone, sets the steepest slope.** On a surface sloped at angle a, the
  surface under the edge of the sock's bottom face is 5.3 tan(a) mm above the tip. The face itself is
  2.6 mm above the tip. That limits a to atan(2.6 / 5.3) ≈ 26°. Keeping 0.5 mm between the sock and the
  plastic brings it to about 21°. The ratio comes from one photo, so it carries no scale error. The
  nozzle's own cone (half-angle ≈ 16° from 12 px narrowing to 4 px over 14 px, too blurred to trust better
  than ±5°) would allow far steeper slopes. Higher parts are not the limit: the sock's upper corners give
  about 35° and the heatsink about 72°.
- **Consequence for the banded approach.** A vertical nozzle with the stock sock can make layers follow
  slopes of roughly 20–25° and no steeper. For a steeper slope, such as the owner's 60° example, the
  layers can only be tilted up to that limit. That shortens the stair-steps but does not remove them. A
  steeper true follow needs hardware changes (a slimmer sock or a longer nozzle). That is the owner's call
  and is not planned.
- **The sock sits lower than `nozzle_height`.** The 4.2 mm in Bambu's presets is greater than the 2.6 mm
  measured here. The engine uses `nozzle_height` as the height of a 4 mm-wide bare nozzle cone
  (`MAX_OUTER_NOZZLE_DIAMETER`, `Print.cpp`) for sequential printing. A soft sock brushing a finished part
  is harmless there, but it smears fresh plastic, so the non-planar check treats the sock as solid and uses
  the measured outline.
- **Not covered by this photo.**
  - The front-to-back (Y) shape of the sock.
  - The front cover and the part-cooling duct, which sit lower than the parts visible here.
  - Which printer this head is from. The 6 mm belt rules out the P2S, and Bambu sells one silicone sock for the X1 and P1 series (X1C, X1E, P1P, P1S).

  A side photo from the left, with the cover on, would settle the first two. Its scale can come from the
  same belt teeth if they are in view, or from the nozzle measured here.

### Cross-check with Bambu's own photos (2026-12-05)

Bambu's wiki page "Complete Hotend Assembly and Related Components Replacement Guide for P1 Series"
(https://wiki.bambulab.com/en/p1/maintenance/complete-hot-end-assembly) shows the P1 hotend with the sock
fitted in 1920 × 1280 photos. Two of them show the sock edge-on, at right angles to each other:
`image10.jpg` (nozzle up) and `image11.jpg` (nozzle pointing right). The outlines were traced in the
browser from pixel brightness against the white background. The photos contain no ruler, so only ratios are
used. The brown residue on the nozzle in both photos makes the protrusion read slightly high, which errs
toward allowing steeper slopes.

| | image10 | image11 | web front photo |
|---|---|---|---|
| Sock width across the photo | 410 px | 360 px | 90 px |
| Nozzle tip to the sock's bottom face | 47 px | 50 px | 16 px |
| Axis to the edge of the bottom face | 170 px | 110–140 px (nozzle not centred) | 33 px |
| Steepest slope, no margin | 15.5° | 20–24° | 26° |

- **Protrusion.** Relative to the sock's width, the nozzle sticks out a little less in Bambu's photos than in
  the web photo. With the 14.5 mm width from the web photo, it comes to about 2.0 mm against 2.6 mm. The
  gap is within the error of a 16 px measurement. Working value: **2.0–2.6 mm**; the smaller one is used.
- **Steepest slope.** It depends on direction because the sock is not square. With 2.0 mm protrusion and
  0.5 mm kept clear, it is **about 12–18°**, the lower figure across the wider side.
- **This suits non-planar printing better than it seems.** The stair-step a planar layer leaves on a slope
  of angle a is layer height / tan(a) wide. With 0.2 mm layers that is 1.1 mm at 10°, 0.35 mm at 30° and
  0.12 mm at 60°. The terraces are worst on shallow slopes, such as the tops of domes and gentle curves,
  which is exactly where the head can follow the surface. Steep walls already look smooth when printed
  planar. Non-planar layers would help them only in strength, by running the lines along the slope, and the
  stock head cannot do that.
- **Plan change.** The feasibility map colours each surface by slope against the measured, direction-
  dependent limit. The first test wedges are 5°, 10°, 15° and 20° instead of 15–60°. One caliper
  measurement of the sock width, or a photo with a ruler, would fix the absolute scale. The slope limits do
  not depend on it.

### Step 2: slope feasibility analysis (2026-12-05, Duo 1)

`src/libslic3r/NonplanarFeasibility.{hpp,cpp}` classify each facet of a mesh placed on the bed. There are no
G-code or GUI changes yet.

- **Head profile.** The head near the nozzle is a list of tiers. Each tier is one part's underside height
  above the nozzle tip and its outline seen from above. The default is the X1/P1 stock sock measured
  above: its bottom face 2.0 mm above the tip, ±5.3 mm along X and ±7.2 mm along Y, with a 0.5 mm margin.
  It is modelled as a rectangle, which is conservative at the corners, where the real sock is bevelled.
- **Limit per direction.** A surface of slope a rising along direction u clears a tier when
  tan(a) × (the tier's farthest reach along u) ≤ height − margin. The followable limit is the lowest of
  these over all tiers. For the stock sock that is 15.8° when rising along X, 11.8° along Y and 9.6° along
  a diagonal, where the rectangle's corner reaches farthest.
- **Classes.**
  - **Not a top surface:** faces down or sideways, including walls.
  - **Flat:** within 1° of horizontal.
  - **Followable.**
  - **Too steep.**

  Each facet also gets its slope, its limit, and the stair-step width a planar layer leaves on it (layer
  height / tan a). The UI can colour by any of them, and the summary gives the area of each class.
- **Local check only.** It tests each facet's own plane. A curved or concave surface can still reach the
  head within its footprint. The G-code collision sweep (step 4) stays the final check.
- **Tests.** `tests/libslic3r/test_nonplanar_feasibility.cpp` covers:
  - the limit along X, Y and the diagonal;
  - wedges from 5° to 45°;
  - a 14° wedge that is followable along X but not along Y;
  - a cube;
  - a sphere's cap against its steeper band;
  - a margin that uses up the clearance.
- **Next.** Show the map in the viewport (with Duo 2, who owns the GUI), add the cover and duct tiers once
  measured, then step 3, the banded layers.

### Step 4 brought forward: toolhead collision sweep (2026-12-05, Duo 1)

The owner asked that nothing ever hits, so the final check came before the layer generator.
`src/libslic3r/NonplanarCollision.{hpp,cpp}` replays the moves in order on a 0.2 mm height map of the
plastic printed so far. That covers travels and wipes, and arcs, which the G-code processor has already
split into straight moves. Every 0.1 mm along each move, before the move's own bead is laid, it requires:

- under the nozzle's flat tip (radius 0.4 mm): no plastic more than 0.25 mm above the tip. More than that
  means ploughing through printed plastic.
- under each head tier: no plastic above (tier height − 0.5 mm margin). On a P1S there are two tiers:
  - the measured silicone sock;
  - the rest of the head as Bambu's presets describe it for printing by object: nothing below
    `nozzle_height` (4.2 mm) within `extruder_clearance_radius` (68 mm). That circle is far larger than
    the real head, so it errs on the safe side.

The result lists the move, the point, the head part and the depth of each hit. A G-code with any hit is not
to be sent. The guarantee covers the parts in the profile; measuring the cover and duct would make it less
conservative, not more safe.

It also fixes the band height. With the head body 3.7 mm above the tip (after the margin), each banded
skin can rise at most about 3.7 mm above the planar body next to it, within the 68 mm circle.

Tests (`test_nonplanar_collision.cpp`):
- planar layers are clean;
- a low move beside a 10 mm wall hits the sock at a 3 mm gap and the head body at 10 mm, and is clean
  at 80 mm;
- a nozzle crossing a printed bead is caught;
- sloped layers are clean at 8° and 12° and refused at 22° and 30°, which matches the facet check's
  15.8° along X. On steep slopes the nozzle's own flat tip also drags through the bead just uphill.

Not yet wired into slicing or sending. That comes with the layer generator and the LAN agent.
