<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0016 — Filament inventory: grams left on every spool

**Status:** Proposed (owner request, 2026-12-05). Not started.

## Goal

Slyce keeps track of how much filament is left on each spool and subtracts what each print uses, so the
owner knows before printing whether a spool will run out. It must work **without an AMS** (a spool on the
external holder) as well as with one.

## How it works

- **Spools.** Each spool is an entry: filament preset, colour, starting net weight (for example 1000 g),
  and where it is loaded (AMS slot, or the external holder). The starting amount can also come from
  weighing the spool on a kitchen scale minus the empty spool's weight, per brand. Slyce never guesses
  the weight.
- **Before printing.** The slice gives the exact grams needed per filament. Slyce compares that with what
  is left and shows a red error when a spool will run out ("needs 38 g, 21 g left"), with the layer
  where it would run out.
- **After printing, subtract only what was used.**
  - Finished: subtract the slice's total for that filament.
  - Stopped, cancelled or failed partway: subtract only what was extruded up to that point. Slyce records
    the cumulative filament used at every layer when slicing, and the printer reports its progress over
    LAN (layer number and percent), so the amount used is the cumulative value at the layer where it
    stopped. If the printer's progress is not available (for example a print started from an SD card),
    Slyce asks the owner at which layer or percentage it stopped, or for a fresh scale reading.
  - Purges, prime lines and flushing are counted, since they come from the same G-code.
- **Without an AMS**, the owner picks which spool is on the external holder when sending the print; Slyce
  remembers it for the next print.
- **Corrections.** A scale reading at any time replaces the computed value, and the history of each spool
  (prints, grams, date) is kept so a wrong entry can be undone.

## To check before building

- Whether OrcaSlicer 2.5.1 already has spool tracking, or an integration with an open-source spool
  database such as Spoolman, that should be reused instead of written again (check the code and the
  licence).
- Exactly which progress fields Bambu printers report over LAN in Developer Mode (see
  [0005](0005-bambu-connectivity.md)), from the printer's own messages, not assumed.
