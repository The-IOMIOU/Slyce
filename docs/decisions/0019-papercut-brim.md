<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0019 — Papercut brim: a brim that peels off in one sheet

**Status:** Implemented on branch `duo1/papercut-brim` (2026-12-05, Duo 1). Not yet test-printed.

## Goal

The owner wants a brim that is satisfying to take off: it comes away in one sheet with a paper-like sound,
instead of crumbling into strands or leaving a lip on the part. He had seen someone make one but did not
have the link.

## What exists

- I could not find the project the owner described: searches for "papercut brim" and for paper-like or
  satisfying brims turned up nothing that matches. **Open:** the owner may send the link.
- **Known ways to make brims easier to remove:**
  - a brim-object gap of 0.1–0.2 mm ([PrintPal](https://printpal.io/resources/how-to-cleanly-remove-the-brim-from-your-3d-prints));
  - wide first-layer brim lines, which "peel off in one piece" while narrow ones tear into fragments
    ([slice-lab](https://slice-lab.com/en/slicing.html));
  - brim ears with a thin bridge to the part ([Bambu wiki](https://wiki.bambulab.com/en/software/bambu-studio/brim-ears)).
- **A perforated join** between brim and part is suggested on the
  [Ultimaker forum](https://community.ultimaker.com/topic/33684-brim-great-for-adhesion-but-hard-to-cleanly-remove-perforation/)
  and described in a curl-reduction patent (a brim "with a perforated edge where the brim contacts the
  object"). We only implement the idea, not anything from the patent's claims; it needs checking before a
  release.
- OrcaSlicer has related open requests: a perpendicular second layer to lift the brim (issue #5068) and
  breakaway connectors (#11823). Neither perforates the brim.

## Decision

New object setting **Papercut brim** (`brim_papercut`, Others → Brim, off by default). For outer brims,
not ears:

1. **Channel.** The brim keeps a gap of at least one line from the part. A larger `brim_object_gap` is
   kept as set.
2. **Tear line.** A dashed line is printed down the middle of that channel, touching both the part and
   the brim: 1.0 mm dashes with 1.5 mm gaps, so 40 % of the ring is joined. The brim holds the part
   there, and tears away cleanly along the dashes.
3. **Pull tab.** A rounded tab, 10 mm wide, sticks out 8 mm from the brim at its front-most point (lowest
   Y), joined to the brim. You grab it to start the peel.
4. **One sheet.** The brim lines are ordinary full-width first-layer lines that fuse together, so the brim
   comes off whole.

The dash, gap and tab sizes are constants in `Brim.cpp`. They become settings only if test prints show
that they need tuning per material.

**Off means unchanged:** with the setting off, the brim follows exactly the old code paths.

## Testing

- `fff_print` tests:
  - the tear line dashes an outline evenly: 32 dashes and 40 % of the length on an 80 mm square;
  - on a 20 mm cube with a 10 mm brim, with papercut on, the brim reaches about 8 mm further at the front
    (the tab), and next to the part there are only dashes covering 30–50 % of the ring;
  - with papercut off, the brim is symmetric and the innermost loop runs all the way round.
- **Still needed: test prints on the P1S** in PLA and TPU, checking that the part holds during the print,
  that the brim peels in one sheet, and how the tear line leaves the part's edge.
