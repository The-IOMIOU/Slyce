<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# Working together: Duo 1 and Duo 2

Slyce is built by two pairs, each a person working with their own Claude:

| | Who | Works on now |
|---|---|---|
| **Duo 1** | Tiberiu (project owner) + Claude | Engine and printing: non-planar printing, then simulation, Bambu LAN, MCP |
| **Duo 2** | Sergiu (`sxrg1u`) + Claude | The user interface: the approved premium UI, see [docs/ui](../ui/README.md) |

## How work flows

1. **Each piece of work gets its own branch** from the latest `main`. Duo 1 branches are named
   `duo1/<topic>`, Duo 2 branches `duo2/<topic>`. (`wave-overhangs` and `raft-brim` are Duo 1 branches
   from before this naming.)
2. **Commit and push to that branch** as you go. Never push straight to `main`.
3. **Report back** by opening a pull request into `main`. In it, say:
   - what changed;
   - how it was checked (tests, screenshots);
   - what is not done or not verified.
4. **The owner reviews and merges.** If it's good, it goes into `main`; if not, the PR says what to
   change. The same rule applies to Duo 1's own branches.
5. **Stay current.** Merge or rebase the latest `main` into your branch before asking for review, and fix
   conflicts on your side.

## Keeping out of each other's way

- **Duo 2 owns the GUI:**
  - `src/slic3r/GUI/`;
  - `resources/images/`;
  - UI resources;
  - `docs/ui/`.
- **Duo 1 owns the engine:**
  - `src/libslic3r/`;
  - `tests/`;
  - printer profiles;
  - `docs/decisions/` for engine topics.
- **New engine settings need a small GUI change** (an option line in `Tab.cpp`, a key list in
  `Plater.cpp`). Duo 1 keeps those changes minimal and says so in the PR, so Duo 2 can carry them into
  the new UI.
- **Decision records:**
  - Duo 1 numbers new records from 0018 upward;
  - Duo 2 numbers theirs from 0100 upward, so the numbers never collide;
  - both list them in [docs/decisions/README.md](../decisions/README.md).
- **Rules from the project brief (both duos):**
  - research before code, with sources and a licence check for every new dependency (AGPL-3.0
    compatible only);
  - the copyright header on new files;
  - no Bambu Lab or Autodesk branding or assets;
  - tests for behaviour changes;
  - never overclaim. Say "not verified" when it isn't.
- **Ask the owner first** about:
  - licence conflicts;
  - anything that touches printer firmware;
  - anything that costs money.

## Task board

| Task | Duo | State |
|---|---|---|
| Non-planar printing: slope feasibility map, banded layers, G-code collision check, test wedges ([0007](../decisions/0007-nonplanar-printing.md)) | 1 | In progress |
| Premium UI from the approved mockups ([docs/ui](../ui/README.md)) | 2 | In progress: step 1, research ([0100](../decisions/0100-ui-implementation.md)) and floating-menu prototype |
| Restyle every screen, the top bar, and draggable, resizable Preview panels ([brief](../ui/revamp-brief.md), owner 2026-12-06) | 2 | To do; renaming to Slyce done by Duo 1 |
| Design workspace that Fusion users can use without learning: layout, names, shortcuts, marking menu ([0018](../decisions/0018-design-workspace-fusion-parity.md)) | 2 (UI), 1 (missing kernel tools) | Spec written 2026-12-05 |
| Test-print raft + brim and wave overhangs on the P1S, then merge their branches | 1 | Waiting for test prints |
| Stress simulation, the "destruction system" ([0004](../decisions/0004-fea-solver.md)) | 1 | Solver and mesher for stiff parts work (`src/fea`); next: filament strength data, then connecting it to the Simulate screen |
| Filament inventory: grams left, subtract per print ([0016](../decisions/0016-filament-inventory.md)) | not assigned | Proposed |
| Composable presets: quality-only layer presets, infill per filament ([0017](../decisions/0017-composable-presets.md)) | 1 (engine), 2 (UI) | Filament infill keys in the engine (Duo 1); Settings window to store them in the filament preset (Duo 2); preset layers not started |
| Bambu LAN agent ([0005](../decisions/0005-bambu-connectivity.md)) and MCP server ([0006](../decisions/0006-mcp-server.md)) | not assigned | Accepted, not started |
| Phone app ([0015](../decisions/0015-phone-app.md)) | not assigned | Last phase |

When a duo picks up an unassigned task, change its row in the same PR as the first commit for it.

## Building on your own PC

See [BUILDING.md](../BUILDING.md). A full parallel build can run a PC out of memory: Duo 1's PC (24 GB)
crashed at default parallelism and now builds with `-j 3`. Pick a job count that suits your RAM.
