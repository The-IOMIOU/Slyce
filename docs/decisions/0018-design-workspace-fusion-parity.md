<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0018 — Design workspace: work the way Fusion users already work

**Status:** Accepted (2026-12-05, Duo 1); layout question answered by the owner the same day. The spec is for the GUI owner (Duo 2); kernel gaps are
Duo 1's.

## Goal

The owner's requirement:

> I want the same 1:1, so anybody with Fusion experience can use ours directly, no learning required.

Someone who knows Autodesk Fusion should find every tool where their hands expect it in Slyce's Design
workspace, under the same name, with the same key and the same click flow.

**What "same" means here.** Copy the layout, grouping, tool names, keyboard shortcuts and interaction
patterns. Do **not** copy Autodesk's icons, artwork, colours or trademarks. The brief bans Autodesk
assets, and functional layout and common CAD terms are not assets.
- Draw our own icons, in Slyce's monochrome style ([docs/ui](../ui/README.md)).
- Never use the names "Fusion" or "ViewCube" in the UI. Call it a "view cube".
- A few tool names may be product terms, for example "Press Pull". Check each one before shipping, and
  use a plain alternative if in doubt.

## Source

Observed directly in the owner's installed Autodesk Fusion on 2026-12-05 (trial; it ends in a few days),
in a new, unsaved Hybrid design that was discarded afterwards. The menus below are read off the screen.
Shortcuts are those printed next to menu entries. Anything not seen is marked "not checked".

## Screen layout

| Area | What is there |
|---|---|
| Top-left application bar | Data panel, File menu, Save, Undo/Redo; document tabs in the middle |
| Below it, far left | **Workspace switcher** button: DESIGN, RENDER, ANIMATION, MANUFACTURE, DRAWING ▸, ELECTRONICS ▸ |
| Toolbar | **Tabs** along the top, then **groups**. Each group is a row of icons with a NAME ▾ label underneath that opens the full menu |
| Left panel | **Browser** tree: document settings (units), named views, origin (planes, axes), bodies, sketches, components. Each node has an eye toggle. **Comments** panel at the bottom left |
| Right side | **Command panel** while a tool runs, for example EXTRUDE. In a sketch the **Sketch Palette** sits there instead |
| Top right of the canvas | View cube |
| Bottom centre | **Navigation bar**: orbit ▾, look at, pan, zoom ▾, display settings ▾, grid and snaps ▾, viewports ▾ |
| Bottom | **Timeline**: start/back/play/forward/end buttons, one icon per feature in order, a draggable end marker, a settings gear at the far right |
| Bottom right | Selection readout, e.g. "1 Profile \| Area : 3670.667 mm^2", "1 Face \| Area" |

## Toolbar tabs and groups (Design workspace)

| Tab | Groups |
|---|---|
| SOLID | CREATE, MODIFY, ASSEMBLE, CONFIGURE, CONSTRUCT, INSPECT, INSERT, SELECT |
| SURFACE | CREATE, MODIFY, ASSEMBLE, CONFIGURE, CONSTRUCT, INSPECT, INSERT, SELECT |
| MESH | CREATE, PREPARE, MODIFY, ASSEMBLE, CONFIGURE, CONSTRUCT, INSPECT, INSERT, SELECT, EXPORT |
| SHEET METAL | CREATE, MODIFY, ASSEMBLE, CONFIGURE, CONSTRUCT, INSPECT, INSERT, SELECT |
| PLASTIC | SETUP, CREATE, MODIFY, ASSEMBLE, CONFIGURE, CONSTRUCT, INSPECT, INSERT, SELECT |
| MANAGE | BOM |
| UTILITIES | MAKE (3D Print), NEST, ADD-INS, UTILITY, INSPECT, CREATE PMI, SELECT |
| SKETCH (appears while sketching) | CREATE, MODIFY, CONSTRAINTS, CONFIGURE, INSPECT, INSERT, SELECT, FINISH SKETCH |

### SOLID menus, in their order (`|` marks a separator)

- **CREATE:** Create Sketch, Create Form, Derive, Automated Modeling | Extrude **E**, Revolve, Sweep,
  Loft, Rib, Web, Emboss | Hole **H**, Thread | Box, Cylinder, Sphere, Torus, Coil, Pipe | Bounding Solid |
  Pattern ▸ (Rectangular, Circular, Pattern on Path, Geometric), Mirror | Thicken, Boundary Fill |
  Create Base Feature, Create PCB ▸, Joint Origin
- **MODIFY:** Press Pull **Q**, Fillet **F**, Chamfer, Shell, Draft, Scale, Combine, Offset Face,
  Replace Face, Split Face, Split Body, Silhouette Split | Move/Copy **M**, Align, Delete **Del**, Remove |
  Arrange, Simplify ▸ | Volumetric Lattice | Physical Material, Appearance **A**, Manage Materials |
  Change Parameters, Compute All **Ctrl+B** | Bill of Materials
- **ASSEMBLE:** Insert Component, New Component, Duplicate With Joints | Constrain Components, Align
  Constraint, Angle Constraint, Center Constraint, Tangent Constraint | Joint **J**, As-Built Joint
  **Shift+J**, Joint Origin, Rigid Group | Drive Joints, Motion Link, Motion Study | Enable Contact Sets,
  Enable All Contact
- **CONFIGURE:** Configure, Display Configuration Table, Create Configuration Rules
- **CONSTRUCT:**
  - User Coordinate System (UCS).
  - Planes: Offset Plane, Plane at Angle, Tangent Plane, Midplane, Perpendicular Plane, Plane Through
    Two Edges, Plane Through Three Points, Plane Along Path.
  - Axes: Axis Through Cylinder/Cone/Torus, Axis Perpendicular To Face, Axis Through Two Planes, Axis
    Through Two Points, Axis Through Edge.
  - Points: Point At Vertex, Point Through Two Edges, Point Through Three Planes, Point At Center of
    Circle/Sphere/Torus, Point At Edge And Plane, Point Along Path.
- **INSPECT:** Measure **I**, Interference, Section Analysis | Curvature Comb, Curvature Map, Draft,
  Environment Map, Isocurve, Zebra | Accessibility, Center of Mass, Minimum Radius | Fastener Stack,
  Find Similar Components, Navigator | Display Component Colors **Shift+N**, Display Mesh Face Groups
  **Shift+F** | History, Sustainability Insights
- **INSERT:** Decal, Canvas, Insert SVG, Insert DXF, Insert Mesh, Insert Component, Insert Fastener,
  Duplicate With Joints, Insert Derive, plus three supplier-catalogue entries (Autodesk partner services,
  not copied)
- **SELECT:** Select; Window Selection **1**, Freeform Selection **2**, Paint Selection **3**; Selection
  Tools ▸, Component Drag, Selection Priority ▸, Selection Filters ▸
- **UTILITIES → MAKE:** 3D Print. In Slyce this is **Send to plate**: the design never leaves the app.

### SKETCH menus

- **CREATE:**
  - Line **L**, Midpoint Line.
  - Rectangle ▸: 2-Point **R**, 3-Point, Center.
  - Circle ▸: Center Diameter **C**, 2-Point, 3-Point, 2-Tangent, 3-Tangent.
  - Arc ▸: 3-Point, Center Point, Tangent.
  - Polygon ▸: Circumscribed, Inscribed, Edge.
  - Ellipse.
  - Slot ▸: Center to Center, Overall, Center Point, Three Point Arc, Center Point Arc.
  - Spline ▸: Fit Point, Control Point.
  - Conic Curve, Point, Text.
  - Mirror, Circular Pattern, Rectangular Pattern.
  - Project / Include ▸: Project **P**, Intersect, Spun Profile, Include 3D Geometry, Project To
    Surface, Intersection Curve, Isoparametric Curve.
  - Sketch Dimension **D**.
- **MODIFY:** Fillet, Chamfer ▸, Blend Curve, Offset **O**, Trim **T**, Extend, Break, Sketch Scale,
  Move/Copy **M**, Change Parameters
- **CONSTRAINTS:** AutoConstrain, AutoConstrain from datum | Horizontal/Vertical, Coincident, Tangent,
  Equal, Parallel, Perpendicular, Fix/UnFix, MidPoint, Concentric, Collinear, Symmetry, Curvature, Polygon.
  The toolbar row shows the same constraints as icons.
- **Sketch Palette** (right side), Options:
  - Linetype (normal/construction), Look At;
  - toggles: Sketch Grid, Snap, Slice, Profile, Points, Dimensions, Constraints, Projected Geometries,
    Construction Geometries, 3D Sketch;
  - a Finish Sketch button.
- **FINISH SKETCH** is a big tick at the right end of the toolbar.

## Interaction patterns that must match

1. **Create Sketch.**
   - The three origin planes appear small at the origin. Clicking one sets the camera to look straight
     at it (view cube shows TOP), shows a labelled grid in mm, and adds the SKETCH tab.
   - Finishing the sketch returns to the previous 3D view.
2. **Drawing.** After R, two clicks make the rectangle. Its horizontal/vertical constraints appear as
   small glyphs at once, and the closed profile is shaded.
3. **Command panel.** For example E for Extrude:
   - The panel opens on the right with a preset dropdown at the top. Its rows are Type, Profiles,
     Start, Direction, Extent Type, Distance, Taper Angle and Operation (New Body / Join / Cut /
     Intersect), then OK and Cancel.
   - If there is a single profile, it is already selected.
   - On the canvas there is an arrow handle, a taper ring and an **inline value box** next to the
     geometry. Typing a number and pressing Enter commits it.
4. **Right-click marking menu.** A radial menu around the cursor:
   - top: *Repeat <last command>*;
   - left side: Delete, Undo, Move/Copy;
   - right side: Press Pull, Redo, Hole;
   - bottom: a *Sketch ▾* drop-down.

   Under it is a context list that depends on what was clicked:
   - **Empty space:** OK (Return), Cancel (Esc), Pan, Zoom, Constrained Orbit, Set/Reset Orbit Center,
     Remove, Show All, Unisolate, Workspace ▸, and the three sketch shortcuts.
   - **A face:** Create Selection Set, Create Sketch, Extrude, Offset Plane, Shell, Edit Feature, Edit
     Profile Sketch, Appearance, Texture Map Controls, Properties, Show/Hide (V), Selectable/Unselectable,
     Find in Browser, Find in Window.
5. **S** opens a small shortcut box at the cursor with pinned tools and a **search field** for any command.
6. **Browser context menu** on a folder: Create Components from Bodies, New Group, Create Selection Set,
   Show/Hide (V), Show All, Selectable/Unselectable.
7. **Timeline.** Each feature appears as an icon. Dragging the end marker rolls the model back. Features
   are edited from their icon (not exercised beyond creating two).
8. **Display settings ▾:** Visual Style ▸, Environment ▸, Graphics Preset ▸, Effects ▸, Object
   Visibility ▸, Camera ▸, Ground Plane Offset, Enter Full Screen **Ctrl+Shift+F**.
   **Grid and snaps ▾:** Layout Grid, Layout Grid Lock, Snap to Grid, Grid Settings, Incremental Move,
   Set Increments.
9. **New design dialog:** Part / Assembly / Hybrid / Drawing / Electronics, and the unit system
   (millimetre, gram).

## Where Slyce's Design tab stands (inherited from OrcaSlicer)

**Kernel.** The fork already has a parametric Design tab: OCCT kernel and SolveSpace constraints
([design-tab.md](../HLSD/design-tab.md)). Its feature types: Sketch, Extrude (blind, symmetric, two-sided,
through all, up to face/vertex), Fillet, Chamfer, Hole, Thread, Shell, Revolve, Sweep, Pattern, Plane,
Loft, Draft, Import, Boolean (new/join/cut/intersect), Cut, Mirror, Axis, Coordinate system, Helix,
Transform, Thicken, Project, Delete face, Rib, surface extrude/revolve/offset/loft/fill, thicken surface,
Mate. Most of the SOLID tab therefore exists underneath. What differs is mainly where things are and
which keys reach them.

**Missing or different, the main ones:**
- Press Pull, Combine as its own tool, Split Body/Face, Offset Face, Scale, Web, Emboss, Coil and pipe
  primitives, Boundary Fill.
- Joints as Fusion does them; the current Mate covers part of this.
- Most of CONSTRUCT's point types.
- The INSPECT analyses beyond measure and section.
- Configurations.
- Sheet metal, plastic, form/T-spline modelling.
- Mesh editing, which is worth having early because people bring STL files.

**Shortcut clashes in the current Design tab** (`DesignPanel.cpp`). Each would surprise a Fusion user:

| Key | Slyce today | Fusion |
|---|---|---|
| E (sketch) | Ellipse | Extrude |
| S (sketch) | Slot | Shortcut/search box |
| P (sketch) | Point | Project |
| M (sketch) | Mirror | Move/Copy |
| H (sketch) | Chamfer | Hole |
| X (sketch) | Extend | not checked |
| A (sketch) | Arc | Appearance |
| P / A / X / F (model) | toggle origin planes / axes / section / place on face | Project / Appearance / – / Fillet |

L, R, C, D, O and T already match.

## Decision

1. **Use Fusion's layout and behaviour for the Design workspace**, as floating panels in Fusion's
   places (see the owner's answer below):
   - tabs with grouped NAME ▾ menus;
   - Browser on the left and Timeline at the bottom;
   - command panel on the right, with the inline value box on the canvas;
   - marking menu, S search box, Sketch Palette, view cube and navigation bar;
   - the same tool names and order as above, where Slyce has the tool;
   - the shortcuts listed above.

   It is drawn in Slyce's monochrome theme with our own icons.
2. **Change the clashing keys to Fusion's.** Move the clashing view toggles to the display settings
   menu or under Shift.
3. **Add Send to plate** under UTILITIES → MAKE, matching 3D Print's place, and as a button. Add
   **Test it** for Simulate.
4. **Order of gaps:**
   1. layout, keys, marking menu and S box (Duo 2);
   2. Press Pull, Combine, Split, Joints and the missing construction geometry (kernel by Duo 1, UI by
      Duo 2);
   3. INSPECT analyses;
   4. mesh tools;
   5. sheet metal, plastic and form modelling last.

## Owner's answer on layout (2026-12-05)

> floating menu, in the same places as fusion

Slyce's floating panels go exactly where Fusion's fixed ones are, so the eye and hand go to the same
spot:

| Floating panel | Position (same as Fusion) |
|---|---|
| Workspace switcher (Design ▾ … Prepare, Preview, Simulate, Device) | top left |
| Toolbar: tabs, then groups with NAME ▾ menus; the SKETCH tab while sketching | across the top, right of the switcher |
| Browser, with Comments under it | left, under the toolbar |
| Command panel (Extrude…) or Sketch Palette | right, under the view cube |
| View cube | top right |
| Navigation bar | bottom centre |
| Timeline | along the bottom |

The panels are Slyce's: dark graphite, rounded and slightly translucent, over the dot-grid viewport, in
monochrome, with colour only for errors (red) and notices (blue). Like the Prepare menu, they can be
hidden or collapsed, but their default places are Fusion's. Hold-to-split does not apply here; the
Design workspace's panels already sit apart.

The mockup is the Design board in [docs/ui/mockups](../ui/mockups/Design.dc.html), pictured in
[design-cad.png](../ui/reference/design-cad.png).

## Not covered

- Fusion's data panel and cloud project management. Slyce works with local files.
- The Render, Animation, Manufacture (CAM), Drawing and Electronics workspaces.
- Default mouse navigation. Fusion offers presets of its own and of other CAD programs; Slyce's camera
  already follows Preferences.
