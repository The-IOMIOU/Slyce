<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0014 — Raft + brim mode (one-switch bed adhesion)

**Status:** Implemented on branch `raft-brim` and verified in software (2026-12-05). Not yet test-printed.

## Goal

One switch for parts that lift or warp: print the object on a 2-layer raft and ring the raft's first layer
with a 10 mm brim joined to it, without setting each option by hand.

## What exists

- **OrcaSlicer and Bambu Studio** (both AGPL-3.0, same engine lineage): a raft and a brim are separate
  settings, and a brim is dropped when the object has a raft. `PrintObject::has_brim()` returns false
  whenever `has_raft()` is true, so "raft + brim" cannot be had at all; the only way is to model a thin
  disc by hand under the part.
- Where both a raft and a brim are generated (when another object on the plate has a brim), the brim is
  grown from the object's own footprint and the raft is then cut out of it, so a "10 mm" brim reaches only
  10 mm minus the raft expansion past the raft.

## Decision

- New object setting `raft_brim_mode` (Others → Brim, "Raft + brim mode"; also available per object),
  off by default.
- **Engine:** with the setting on and raft layers above zero, `has_brim()` stays true, and the brim is
  grown from the outline of the raft's first layer instead of the object's footprint. Width and gap are
  measured from the raft edge. Types with an outer brim (outer, outer + inner, auto, ears) give a plain
  outer brim of `brim_width`; inner brims do not apply to a raft. Support trimming against the brim, which
  only applies without a raft, is guarded explicitly so it never cuts the raft.
- **UI:** switching it on fills in 2 raft layers (only if raft layers were 0), outer brim, 10 mm width and
  0 mm gap, like spiral vase mode fills in its settings. All stay editable; switching off changes nothing
  else.
- **Off means unchanged:** with the setting off, slicing follows exactly the old code paths, so Bambu
  parity is unaffected.

## Testing

- `fff_print` test "Raft + brim mode rings the raft with a brim of the set width": with the mode off a raft
  still drops the brim; with it on, the brim reaches the set width past the raft on every side and none of
  it lies on the raft.
- G-code of the P1S/P2S parity cases unchanged with the mode off.
- Real print on the P1S before calling it working.

## Verification (2026-12-05, Release build)

- The new test passes; the full `fff_print` (650 cases) and `libslic3r` (1674 cases) suites pass.
- Mode off: the P1S and P2S parity cases (cube, 45° ramp, square tube) slice to identical G-code, apart from
  the new setting's own line in the config dump.
- Mode on, 20 mm cube with the P1S PLA presets: 2 raft layers (z 0.2 and 0.5), object from z 0.8. The raft's
  first layer spans 26.5 mm and the brim, printed on that same layer, 44.8 mm: about 9.2 mm past the raft per
  side between line centres (the brim width is rounded down to whole loops, as for any brim).
