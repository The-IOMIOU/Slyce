<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0021 — CAD features made for 3D printing

**Status:** Proposed (2026-12-05, Duo 1). The kernel work is Duo 1's; the panels and menus follow
[0018](0018-design-workspace-fusion-parity.md) and are Duo 2's.

## Goal

The owner wants the Design workspace to have tools aimed at printed parts: mesh tools such as insert
mesh and subdivide, and **joints that fit when printed**, plus anything else that makes a part print
well first time.

## What exists in the inherited Design tab

- `GeometryEngine::mesh_to_brep` turns an STL/OBJ/3MF mesh into a solid. Import exists for STEP, SVG
  and text.
- The Prepare side already has mesh repair, simplify, and the cut tool with dowel and plug connectors.
- Texture displacement (`TextureBake`) already contains mesh refinement code to reuse.

## Proposal

**Mesh** (Fusion's MESH tab):
- Insert mesh into a design.
- Subdivide, either uniformly or only where the mesh is coarse.
- Smooth, reduce, repair, and convert a mesh to a solid (which already exists).
- Remesh before converting, so fillets and booleans work on scanned or downloaded models.

**Fits that print.** A fit setting per printer and material: press, snug, slip or free, each a
clearance in mm. It starts from common values (about 0.1 / 0.15 / 0.2 / 0.3 mm), is calibrated by a
printed tolerance test, and every joint below uses it.
- **Joints:** pin and hole, peg, sliding rail, and dovetail. Each is generated with the clearance built
  in.
- **Snap-fits:** a cantilever hook whose length and thickness are worked out from the material's allowed
  strain (PLA, PETG, TPU), so it bends without snapping.
- **Print-in-place hinge:** pin, knuckles and gaps sized for the nozzle and layer height.
- **Split for the bed:** cut a part that is too big into pieces with dovetail or pin connectors, and
  the fit applied.
- **Printable threads:** modelled threads with the fit's clearance, and a coarse profile below a set
  size.

**Checks while designing:**
- overhangs and the steepest slope a nozzle can follow (reusing [0007](0007-nonplanar-printing.md));
- walls thinner than two lines;
- holes and gaps smaller than the nozzle can make.

**One-click fixes:**
- a chamfer on the bottom edge against elephant's foot;
- teardrop-shaped horizontal holes, so the top of the hole prints without support;
- turning flat overhangs into 45° chamfers.

## Order

1. Insert mesh, and mesh to solid, in the Design workspace.
2. Fit setting plus pin/hole and snap-fit, with a tolerance test print.
3. Subdivide and smooth.
4. Dovetail split, hinge and threads.
5. The checks and the fixes.

## Not decided

The clearance defaults, which come from the owner's tolerance test prints on the P1S.
