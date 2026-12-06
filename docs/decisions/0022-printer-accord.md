<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0022 — Printer accord: a person approves what reaches a printer

**Status:** Implemented on branch `duo1/printer-accord` (Duo 1). It compiles and has not yet been tried with a
real or fake printer. See "Verification".

## Goal

The owner wants AI agents to slice, model and "send prints with accord" (0006). Upstream's MCP server
(OrcaSlicer#17819, merged into Slyce by `duo1/upstream-sync`) gives agents `print_start` and `printer_send`.
Those commands open the Print dialog and then let the agent fill it in and press its Print button
(`docs/HLSD/mcp-tools.md`, "The printing commands' dialogs"). The agent can also click anything in the Device
tab, such as jog, heat and print from storage, through `widget_click`, and run JavaScript in a print host's web
page. Its `print_resume` command resumes a paused print. Slyce's rule (CONTRIBUTING.md, 0006) is that nothing
physical happens on a printer unless a person approves it in the app.

## What exists upstream

- **Windows hidden from agents.** A window named `Mcp::kHiddenFromAutomation` is never seen by the MCP GUI tools.
  `widget_list` and locators skip it, keys don't reach it, and dialog tools and auto-answer rules don't track it
  as a modal. JavaScript is never run in its web views. Upstream uses it for Action Replay's prompts and the
  Run Script panel (`src/slic3r/GUI/Mcp/WindowNames.hpp`).
- **One function per print route.** Every Bambu-protocol print start goes through four `NetworkAgent` functions:
  `start_print`, `start_local_print`, `start_local_print_with_record` and `start_sdcard_print`. The routes that
  reach them are the Print dialog, calibration, the task manager for multi-device sends, and plugins. Every
  print-host upload goes through `PrintHostJobQueue::upload_job`.

## Decision

While the automation runtime is running this session (`GUI_App::automation_if_started()`), the following
actions wait for a person's answer in a dialog named `kHiddenFromAutomation`. The runtime runs when the MCP
server is on, or when a script or replay has run. The dialog's default button is "Don't approve".

| Action | Where it is gated | Without approval |
| --- | --- | --- |
| Start a print (Bambu and other network-agent printers) | the four `NetworkAgent` print starts | the job ends as cancelled (`BAMBU_NETWORK_ERR_CANCELED`), with no retry through the cloud |
| Upload and print, or upload to the printer's queue | `PrintHostJobQueue::upload_job` | the file is uploaded, but nothing prints |
| Resume a paused print | `Ops::send_job_command` (`print_resume`, Speed Dial) | refused, `not_approved` |
| Device, printer web view, Multi-device and Calibration tabs | page names set to `kHiddenFromAutomation` in `MainFrame` | agents can't see or click them |

- **Pause and stop are not gated.** They only make a printer safer.
- **Reading a printer is not gated.** `printer_status` still works.
- **The gate waits on another thread.** It sits where the work runs. A call from a worker thread waits for the
  UI thread's answer, and gives up as "not approved" if Slyce closes first.
- **A person printing by hand is asked too.** When the runtime is on, a person who presses Print themselves is
  also asked once. That is the price of a gate that does not have to guess who clicked. With the MCP server off
  and no script run, nothing changes.

Code: `src/slic3r/GUI/Slyce/PrinterAccord.{hpp,cpp}`, plus small `// Slyce:` hooks in `NetworkAgent.cpp`,
`PrintJob.cpp`, `PrintHost.cpp`, `PrinterOps.cpp` and `MainFrame.cpp`.

## Not covered (known gaps)

- **Synthetic input from outside Slyce.** A program that moves the OS mouse, as computer-use tools do, can click
  any window, the accord dialog included. That is outside what an app can enforce.
- **Python plugins.** They run without the automation runtime, so their print starts are gated only while the
  runtime is also running. Plugins have their own permission system upstream.
- **Slyce's own Bambu LAN library (`duo1/bambu-lan`).** It is not wired into the GUI yet. When it is, its
  print, heat and move commands must call `request_accord()` too.
- **Upstream's MCP sweep.** Tests that click inside the Device or Calibration tabs will fail by design. None was
  found that sends a print (`docs/HLSD/mcp-server.md`: "No sweep test sends a print job").

## Verification

- Built as part of the integration build. Not tried yet. The planned check is to drive Slyce with `--mcp`
  against a fake OctoPrint host on localhost:
  - call `printer_send`, then Upload and Print in its dialog;
  - see the accord dialog appear and confirm it is missing from `widget_list`;
  - answer "Don't approve" and check that the host received the file with `print=false`.
