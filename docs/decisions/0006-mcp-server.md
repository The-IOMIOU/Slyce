<!-- Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0 -->
# 0006 — MCP server

**Status:** Accepted (implementation is phase 3).

## What we found

- The official SDKs are listed at [modelcontextprotocol.io/docs/sdk](https://modelcontextprotocol.io/docs/sdk)
  and live in the [modelcontextprotocol GitHub org](https://github.com/orgs/modelcontextprotocol/repositories):
  TypeScript, Python, C#, Go, Rust, Ruby, Java, Kotlin, PHP, Swift. **There is no official C++
  SDK.**
- [modelcontextprotocol/python-sdk](https://github.com/modelcontextprotocol/python-sdk) is MIT
  licensed (compatible).
- Slyce already embeds CPython for plugins (inherited from OrcaSlicer).

## Decision

- `slyce-mcp`: a separate Python process built on the official **Python** MCP SDK, speaking stdio
  (and optionally streamable HTTP) to MCP clients.
- It talks to a running Slyce app through a **local control API** (JSON over a loopback socket,
  random per-session token written to the user data dir). With no app running it can still slice
  headlessly through the Slyce CLI.
- Tool groups: CAD (create/modify features), model import/export, slicing with chosen presets and
  overrides, simulation run + results, printer `status` / `send` / `start`.
- **Confirmation:** every physical or destructive action (start print, heat, move, delete files on
  the printer, overwrite a project) produces a confirmation prompt **inside the Slyce app**; the
  MCP call blocks until the user answers, and a denial is returned to the client as an error.
  The MCP server cannot bypass this because the gate lives in the app.
- The in-app AI assistant ([0010](0010-strengthening-and-ai.md)) calls the same control API.
- Setup docs for Claude Desktop / Claude Code, Codex CLI, and generic MCP clients ship with it.

## Why not a C++ MCP server inside the app

No official C++ SDK, and the brief requires the official SDK. Keeping it out of process also means
a misbehaving client cannot crash the app.

## Update (2026-12-05): adopt upstream OrcaSlicer's MCP server

**What changed:** upstream OrcaSlicer is building its own MCP server, on the branch `feature/mcp`
(last commit 2026-11-16, not yet in upstream's `main`). It is far more complete than what this record
planned:
- **In process**, in `src/slic3r/GUI/Mcp/`, with its core in a separate library `libslic3r_automation`
  that is tested without the GUI.
- **Transport:** loopback Streamable HTTP on `127.0.0.1:13619/mcp`, with a bearer token kept in the
  user's data folder. There is a stdio bridge (`orca-slicer --mcp-stdio`) for clients that need one.
  Host and Origin are checked, and Windows is supported.
- **Tools:**
  - project and plates, presets and settings, slicing and layers;
  - the scene, camera views and screenshots;
  - the CAD Design tab (`McpToolsCad.cpp`, about 4,800 lines) and the UI;
  - jobs, a journal, recording and replay.
- **Licence:** AGPL-3.0, the same as Slyce.

It does not use an official MCP SDK; it implements the protocol itself, against the 2025-06-18,
2025-11-25 and 2026-07-28 spec versions.

**Decision:** take upstream's server instead of writing `slyce-mcp`.
1. **Bring it in.** Upstream's branch sits on about 270 newer upstream commits, so taking it means
   syncing Slyce's `main` with upstream first, then merging `feature/mcp` on its own branch, or taking it
   once upstream merges it. Either way it is a large merge against Slyce's parity work. It gets its own
   branch, a full build and the full test suites before it goes into `main`.
2. **Then add Slyce's tools on top:**
   - send to a Bambu printer over LAN ([0005](0005-bambu-connectivity.md)): status, upload, start, pause,
     stop;
   - the non-planar slope check and collision sweep ([0007](0007-nonplanar-printing.md));
   - simulation runs and reports ([0004](0004-fea-solver.md));
   - strengthening ([0010](0010-strengthening-and-ai.md));
   - papercut brim, raft + brim and the shoe infills, as settings.
3. **"With accord" stays the rule.** Every physical action needs the person's approval **in the Slyce
   window**: starting or stopping a print, heating, moving axes, deleting files on the printer. The call
   waits until they answer, and a refusal comes back to the AI as an error. The gate is in the app, so no
   client can bypass it. Reading state, slicing and modelling need no approval.

The official-SDK requirement of the original decision is set aside for this: a mature AGPL implementation
already exists, and building our own would duplicate it.
