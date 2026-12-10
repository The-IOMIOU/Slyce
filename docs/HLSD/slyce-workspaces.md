# Slyce workspaces in their own windows

On a second monitor, a workspace can sit next to the slicer instead of behind a tab. It is part of the Slyce
look: while the "Floating menu (prototype)" switch is off nothing here is active and the main window is Orca's.
The code is `src/slic3r/GUI/Slyce/WorkspaceWindow` and the `slyce_*` functions of `MainFrame`.

## What detaches

Device (`monitor`) and Simulate (`simulate`). A workspace is opened by dragging its chip out of the floating
menu and dropping it outside the menu, or from the menu's "..." list. Detaching moves the page itself out of
the main tab book into a frame without a parent, so the window has its own taskbar entry and does not
minimise with the main window. There is no second instance of any page: the panel keeps its state, and every
lookup that reaches it through its `LazyInstance` statics or a stored pointer keeps working.

Prepare and Preview do not detach: they are one `Plater` with shared canvases and the sidebar. Design does not
either: its viewport shares the plater's camera, and the app has a single ImGui context, which the canvases
use one frame at a time.

## A detached page is still part of the app

The tab is not in the book while its page is away, so code that asks the book has to count it as present:

- `Notebook::SelectPageByName` asks a hook when it finds no page, and the hook raises the window. Every
  "go to Device" path goes through this.
- `MainFrame::slyce_has_tab` is true for a detached tab, so the floating menu keeps its chip and marks it.
- `MainFrame::show_device` treats a detached Device page as placed. When the printer needs the other Device
  page (native or web), the one in the window is put back and the new one takes its place there.
- The window forwards global shortcuts to the main frame.
- Theme and DPI changes reach the pages through the main frame; the window handles its own frame, the
  dark-mode walk and its own display's DPI.

## Web views move only by being recreated

`wxWebViewEdge` binds to the top-level window it is created in and unbinds from whichever one it is destroyed
in. `PrinterWebView` therefore destroys its web view before each move, in both directions, and recreates it
on the next show, which reloads the page.

The native Device panel has a web view of its own for some cameras, which is not recreated. It stays bound to
the window it was created in, so the page is always put back before the app shuts down: the web view is then
destroyed under the main window.

## Re-docking

A page returns to its place in the order Preview, Simulate, Device; positions are given as "after this tab",
because optional tabs shift indices.

- Closing the window puts the page back and forgets that it was detached.
- `MainFrame::shutdown` puts every page back before anything is torn down, and remembers them, including
  across a GUI rebuild (language change).
- Turning the Slyce look off puts every page back, before the Simulate page leaves the tab bar.
- Reloading the network plug-in puts the Device page back, as it navigates away from the tab.

Once startup is over, remembered workspaces open in their windows again.

## App config

- `slyce_workspace_<key>`: the window's rectangle and maximised state (`WindowMetrics`), kept on a connected
  display when it is restored. Wayland has no global coordinates, so only the size applies there.
- `slyce_workspace_<key>_detached`: whether to open the workspace in its window at the next start.

`<key>` is `device` or `simulate`.
