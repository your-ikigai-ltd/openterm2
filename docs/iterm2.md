# What iTerm2 has, and what openTerm2 has of it

Made by going through the public documentation of iTerm2 3.7. `[x]` is done, and a test has tried it. `[~]` is written but only
partly tested, or something of it is missing, which the line then says. `[ ]` isn't there yet. `[-]` can't be or makes no sense on
Linux, with the reason.

**The front ends differ in a few things.** Panels, menus and settings are in all four. Pages of the web show in GTK 4 and GTK 3;
with Qt and in Cascabel they open in the desktop's browser. Cascabel has nothing to choose files with, so paths are typed there,
and no way for an app to have a key that works everywhere, so a shortcut of the desktop runs `openterm2 --toggle` instead.

## Terminal and text
- [x] Pictures: PNG, JPEG, GIF, WebP, BMP, sixel, and kitty's protocol. [~] Moving ones, and files shown as documents
- [x] Ligatures, text from right to left, signs of several letters, a second font
- [~] Double width and height, margins, rectangles, colours for light and dark, buttons, blocks of code, folds
- [~] Keys as programs ask for them: kitty's protocol with all flags, modifyOtherKeys, CSI u
- [~] The sequences of OSC 1337, 6, 9;4, 22, 72, 7501 and 21337
- [-] Thin strokes and other choices about Apple's way to draw letters

## Shell integration
- [x] bash, zsh, fish, tcsh, nu and xonsh; the 18 utilities; `it2` and the Python package
- [x] Marks, the last command with its status, the command above that has scrolled away
- [~] Command history, recent folders, choosing a command with a click, alerts, folds, profiles that switch by themselves
- [~] Files to and from other computers. Only tried with a stand-in for ssh

## Sessions, tabs and windows
- [x] Splitting, undoing a close, burying, broadcasting, arrangements, dragging tabs to other windows
- [x] Groups of tabs, with names and colours. [~] In GNOME's tab bar, a group's name is in front of its first tab
- [x] The compact and the minimal look, with the tabs in the title bar, and the window's name beside them
- [x] Tabs at the top or at the bottom. [ ] At the left or right side
- [x] Tabs from the keyboard: arrows, numbers, and Ctrl+Tab through the recent ones, with a list while Ctrl is held
- [~] Floating panes, pinned tabs, archives, bringing back the last windows, notes, clippings, workgroups, the cockpit
- [~] Styles of windows. On Wayland no app can choose where its window is, so only the size is right at an edge
- [x] Windows with a hotkey, and a key that shows and hides all windows. The desktop asks once, and decides where the window is
- [x] Keeping programs alive when the app crashes, with a small helper that holds their terminals

## Doing things
- [x] Triggers on text. [~] Triggers on the other 14 events, and most of the 32 actions
- [x] Variables, badges, session status. [x] Scripts with Python over a socket
- [x] tmux integration: windows, panes, splitting from both sides, detaching, hiding. [~] Its dashboard, pausing, copying
- [~] Status bar with 24 components, smart selection, opening files, copy mode, coprocesses, dynamic profiles, URLs of our own
- [~] Password manager with the keyring and five others. The others are written from their documentation and never tried
- [~] AI chat with permissions, a guide to a goal, and the integration of Claude Code. Never tried with a real key
- [x] Web pages in a session, with WebKitGTK: tabs, panes, finding, history, bookmarks, a view for reading, filling in passwords,
  blocked sites, scripts. [ ] Copy mode, triggers and instant replay in a page
- [x] Pages of scripts in the toolbelt and over the status bar
- [-] Touch Bar, AppleScript and Automator are Apple's. The companion app is only for iPhones

## Menus and settings
- [x] Every menu, except: updates come from packages, and secure keyboard entry is what Wayland does for every window
- [x] Copying only commands or their output, printing the screen, the selection or everything, duplicating a session to a tab, a
  window or a pane, a new tab beside this one, the window's size from the menu, one window as an arrangement
- [ ] Found by comparing the menus with those of 3.7's source: copying without prompts as HTML and Markdown, a selection that stays
  between the borders of a program, what an alert on a mark does, a list of the keys of copy mode, a single source for
  broadcasting, pausing a pane of tmux, moving several chosen tabs at once
- [-] Windows side by side or in a cascade, and locking a window's place: on Wayland the desktop does that
- [x] Every setting that there is can be reached in the window
- [x] Transparent windows, and blur behind them where the desktop has `ext-background-effect` (GNOME 51 does, Cascabel not yet).
  How strong it is, is up to the desktop, so there is no radius
- [-] Remapping Ctrl, Alt and Super, which the desktop's own settings do for all apps
- [x] The password manager closes, and forgets what was unlocked, when the screen is locked

Left out on purpose, since nothing on Linux needs them or the desktop has its own: icons in the menu bar,
animated cursors, choosing a workspace, GPU settings, and encodings other than UTF-8.
