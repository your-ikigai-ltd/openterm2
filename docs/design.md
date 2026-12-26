# How openTerm2 is built

The core (`src/*.rt`, Rattle's Rust dialect, only `std`) does everything that isn't a widget. Hosts in `ui/` give it windows.
`App` is in `app.rt`, and other files add to it with `impl App` blocks.

| file | what is in it |
|---|---|
| `app.rt` | windows, tabs, panes, input, sizes, time |
| `actions.rt` | `Action` (menu entries, with their shortcuts), `MENUS` in iTerm2's order, `Deed` (an action with a parameter: keys, menus, clicks, snippets, status bar, smart selection all use it) |
| `menus.rt` | the menus as they are now, as a flat list with depths; `App::choose` runs what was chosen. Numbers from `DYNAMIC` are places in `App::deeds` |
| `deeds.rt` | `App::act` (an `Action`) and `App::run` (a `Deed`) |
| `events.rt` | what programs ask for (`screen::Event`), triggers, automatic profile switching, status, titles |
| `vars.rt` | variables and functions of iTerm2's expressions (`expr.rt`) |
| `frame.rt` | title bars that also have the tabs: the buttons of the window, moving, resizing, and the colours of the minimal look. GTK 4 has header bars of its own for that (`arrange_bars` in `ui/gtk4.c`) |
| `view.rt` | drawing: panes, title bars, status bars, badges, overlays, and what the pointer hits (`Hit`) |
| `switch.rt`, `more.rt` | the list of recent tabs, and smaller actions of the menus |
| `boards.rt` | panels: a `Board` describes itself with `ui::Page`, and hosts draw it with real widgets |
| `keep.rt` | arrangements, archives, undo close, restoring after a crash |
| `errands.rt` | commands that run beside the app, and what to do with their output |
| `monitor.rt` | CPU, memory, network, battery, git for the status bar |
| `tmux.rt`, `workgroup.rt`, `server.rt` (the socket for scripts, docs/api.md), `chat.rt`, `passwords.rt` | as they say |

Settings are lines in `~/.config/openterm2/config` (`config.rt` has the tables `GLOBAL` and `PROFILE`). Lists are numbered lines with
JSON: `trigger.1`, `smart.1`, `snippet.1`, `action.1`, `workgroup.1`; keys are `bind.Ctrl+Y = send_text: hi`. A single session
has settings of its own in `Session::own`, which go before its profile's.

## Panels

A host calls `ot_own_panels` if it can show them. Then `OT_PANEL` says that a panel is new or has something new, `ot_panel`
describes it, and `ot_panel_set` tells what the user did. The description's first line is

    panel <kind> <window> <x,y,width,height> <title> <flags>

where the kind is `window`, `sheet` (belongs to a window), `side` (the toolbelt) or `over` (over the terminal at a place, in points).
The lines after it are those of the settings window (see `shim/openterm2.h`).

No code of iTerm2's is in here, only what its public documentation says.

## Panels without a toolkit

Cascabel's program is plain Wayland, so `sheet.rt` lays out and draws the same descriptions there. Those over or beside a terminal
are put on its picture, and the others get windows of their own. `App::panel_changed` is the one place that decides whether the
host is told or a sheet is drawn.

## Keys that work everywhere

`hotkey.rt` asks the desktop's GlobalShortcuts portal. Several openTerm2 may run, so one of them owns a name on the bus and only
that one listens. A hotkey window is an ordinary window that is hidden instead of closed, and it goes when it loses the keyboard.

## Pages of the web

A page is a session without a shell. `web.rt` knows addresses, places and history, and `ui/web-gtk.h` has the browser, which is
loaded with `dlopen` for the first page. The host is told where a page is each time that changes, and shows it over the picture.

## After a crash

A shell ends when nobody has its terminal open. `shim/keeper.c` therefore holds each one open too, and gets a copy from
`ot_pty_start`. An app that ends says so, and then the keeper lets go. One that vanishes doesn't, and the next one asks for what is
left, and matches it by process with the windows that were saved every 20 seconds.
