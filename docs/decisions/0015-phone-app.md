<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0015 — Phone app

**Status:** Proposed; the last phase. Research not started, so nothing below is decided yet.

## Requirements (from the owner, 2026-12-04)

1. Send G-code to a printer and start the print.
2. Watch the printer's camera.
3. A built-in slicer for local files with the full settings, nothing locked away.
4. Built-in browsing of online 3D-model sites, for when the model is not a local file.

## Constraints already decided elsewhere

- Printer connection follows [0005](0005-bambu-connectivity.md): LAN in Developer Mode; no use of Bambu's
  cloud that would break its terms or security.
- AGPL-3.0, and every dependency must be compatible ([decision index](README.md)).
- The slicer should be Slyce's own engine (libslic3r), not a separate one, so phone and desktop slice alike.

## To research when this phase starts

- Running libslic3r on Android and iOS: build toolchain, memory limits on large models, and whether to
  slice on the phone or on a Slyce desktop on the same network (or offer both).
- UI framework for the app and how it shares settings and presets with the desktop app.
- Camera access per printer model over LAN, from primary sources.
- Which model sites have terms and APIs that allow browsing and downloading from a third-party app, and
  their licences for the models themselves.
- App-store rules for AGPL apps and for apps that download and run printer jobs.
