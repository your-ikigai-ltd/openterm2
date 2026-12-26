# openTerm2

A terminal for Linux in the spirit of [iTerm2](https://iterm2.com): split panes, instant replay, shell integration and inline
images. It is an app of its own, with its own name, look and code. It is native on Cascabel (a
desktop of ours that isn't public yet), GTK 4, GTK 3 and Qt 6. The core is written in
[Rattle](https://github.com/anthropics/rattle), and contains no code of iTerm2's.

openTerm2 is an independent project. It isn't made, endorsed or supported by iTerm2 or its author.

![openTerm2 with three panes](data/screenshot.png)

    tools/build-core.sh && tools/build-ui.sh   # build
    bin/openterm2                              # run it from here
    tools/install.sh                           # install it for your user, and `tools/install.sh remove` to undo that
    tools/build-deb.sh                         # make Debian packages in build/deb
    tests/all.sh                               # every test, in hidden desktops, or `tests/all.sh core`, `gnome`, `more` or `settings`

## What it does

| | Cascabel | elsewhere |
|---|---|---|
| Split beside, below | ⌘D, ⇧⌘D | Ctrl+Shift+D, E |
| New tab, tab 1 to 9 | ⌘T, ⌘1 to ⌘9 | Ctrl+Shift+T, Alt+1 to 9 |
| Next and previous pane, or by direction | ⌘] ⌘[, ⌥⌘ and arrows | Ctrl+Shift+] [, Alt+Shift and arrows |
| Maximize a pane | in the Session menu | Ctrl+Shift+Return |
| Type in all panes of a tab | ⌥⌘I | Ctrl+Shift+I |
| Find, next, previous | ⌘F, ⌘G, ⇧⌘G | Ctrl+Shift+F, G, H |
| Instant replay: what the screen showed before | ⌥⌘B | Ctrl+Shift+B |
| Previous and next prompt | ⇧⌘↑ ⇧⌘↓ | Ctrl+Shift+↑ ↓ |
| Select the last command's output | ⇧⌘A | Ctrl+Shift+O |
| Clear all but the prompt | ⌘K | Ctrl+Shift+K |
| Settings | ⌘, | Ctrl+, |

Every shortcut can be changed in Settings > Keys.

In GNOME, tabs, menus and questions are libadwaita's own, and they follow its theme. Tabs can be dragged, also out into a
window of their own. Without libadwaita, the GTK 4 program draws them itself, as the other ones do. The right button has a
menu everywhere.

⌘ or Control and a click opens a link. ⌥ and a drag selects a block. Shift gives the mouse back when a program has it.

bash, zsh, fish, tcsh, nu and xonsh get marks beside their prompts by themselves: blue, or red if the command failed. They also tell where new tabs
start, and give a notification when a long command is done and the window isn't in front. `imgcat` shows pictures, and
`utilities/` has 17 more such helpers.

**More than a terminal:** triggers, a toolbelt, a composer, a status bar, badges, snippets, a password manager, tmux windows as
tabs (`tmux -CC`), scripts in Python, an AI chat, web pages in a pane, and windows that a key brings up from anywhere. If
openTerm2 crashes, what runs in it goes on, and is there again when it starts.

## Settings

The settings window has the layout of iTerm2's: General, Appearance, Profiles, Keys, Shortcuts, Arrangements, Pointer and Advanced,
with a search field that goes to a setting. Every control does something, at once and in every open window.

- **Profiles** have colours, a font, a window, a command, a folder and so on of their own. The Profiles menu opens a tab with
  one. New windows and tabs have the one with the star, and a split has that of its pane.
- **Colours** come from 14 presets, an iTerm2 `.itermcolors` file, a kitty theme, or one by one, and can differ for light and
  dark mode. They can be exported as `.itermcolors` too.
- **Title bar** in Appearance is Regular, Compact (the tabs are in it, so there is one bar less) or Minimal (and it has the
  colours of the terminal). In the file that is `title_bar = compact`.
- **Transparent and blurred windows**: Settings > Profiles > Window > Transparency, and below it *Blur what is behind the
  window*. In the file that is `opacity = 0.8` and `blur = yes`. The blur needs a Wayland desktop with `ext-background-effect`.
- **Tabs from the keyboard**: Ctrl+Shift+Left and Right (or Ctrl+Page Up and Page Down), Alt and a number, and Ctrl+Tab for the
  one from before. Hold Ctrl to see a list. In Cascabel, ⌘← and ⌘→, ⌘ and a number, and Ctrl+Tab.
- **Arrangements** are the open windows with their tabs, panes, folders and profiles, by a name. One can open at the start.

All of it is in `~/.config/openterm2/config`, one `name = value` in a line. The window changes only the line that it has to, and
keeps notes and everything else. Lines below a name in brackets, like `[Server]`, are another profile's. Settings > Advanced
lists every name, and `openterm2 --set=NAME=VALUE` sets one for a single run. The font is the one that the desktop has for
terminals, unless the settings name another.

## Parts

| | |
|---|---|
| `src/*.rt` | the core, which `docs/design.md` goes through: `parser.rt` and `screen.rt` are the terminal, `session.rt` one shell, `app.rt` windows, tabs, panes and input, `draw.rt` and `glyphs.rt` the pictures, `config.rt` the settings file, `settings.rt` what is in the settings window, and `panel.rt` and `sheet.rt` the settings and panels for Cascabel, which has no toolkit |
| `shim/openterm2.h` | the core's interface for C. A new toolkit needs only this |
| `ui/` | one program for each desktop, with its real windows, menus, clipboard and input method. `bin/openterm2` picks one. `settings-*.h` are the settings window, `panels-*.h` the panels, and `web-gtk.h` web pages |
| `shim/keeper.c` | the helper that keeps programs alive after a crash |
| `utilities/`, `python/` | commands and a Python package for scripts; `docs/api.md` is what they talk |
| `shell/` | what the shells load |
| `data/cascabel.patch` | changes to Cascabel: a `terminal` setting, ⌘W for panes, and openTerm2 in its list of terminals |

`font.rt`, `raster.rt`, `paint.rt` and `theme.rt` are copies of Cascabel's, and `dbus.rt` has two functions more than its.

Rattle has no binary release, so `tools/build-core.sh` builds the sources with `rustc`, as Cascabel does. They haven't been
through Rattle's own compiler yet.

## Building

On Debian and Ubuntu it needs these, and Rust's nightly of 2026-08-15 (or `TOOLCHAIN=` and another one, like `TOOLCHAIN=+nightly`):

    sudo apt install gcc g++ libwayland-dev wayland-protocols libxkbcommon-dev libgtk-4-dev libgtk-3-dev qt6-base-dev
    rustup toolchain install nightly-2026-08-15

`tools/build-ui.sh gtk4` builds the program for one desktop only. The tests run in hidden desktops, so `tests/all.sh` also needs GNOME
Shell and `dbus-run-session`, and those for Cascabel need Cascabel. `tests/run.sh` tests the core, and needs neither.

## Not there yet

`docs/iterm2.md` goes through what iTerm2 has, and says for each part whether openTerm2 has it and whether a test has tried it. In
web pages, copy mode, triggers and instant replay are missing. The AI chat, password managers
other than the keyring, and real `ssh` connections are written from documentation and tests with stand-ins.

## Licence

[MIT](LICENSE). `THIRD-PARTY.md` has what others made. iTerm2 is a program of George Nachman's. Its name is here only to say what
openTerm2 is like, and what works with it.
