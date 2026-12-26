# The interface for programs

Programs control openTerm2 over a Unix socket, or through the terminal that they run in. `utilities/it2` and `python/openterm2`
use this, and need everything in here. `tests/fake_server.py` is a small server that does it all without a terminal.

- [Connections](#connections) · [Things and their names](#things-and-their-names) · [Methods](#methods) · [Events](#events) ·
  [Functions of scripts](#functions-of-scripts) · [Keys of profiles](#keys-of-profiles) · [Preferences](#preferences) ·
  [What the terminal has to do for the shells](#what-the-terminal-has-to-do-for-the-shells) ·
  [Sequences that the utilities send](#sequences-that-the-utilities-send)

## Connections

**Socket.** openTerm2 listens on `$XDG_RUNTIME_DIR/openterm2/PID.sock`. The folder has mode 0700 and the socket 0600, and the
socket goes away with the program. Every session has its path in `OPENTERM2_SOCKET`. A program without that takes the newest
`*.sock` in the folder that answers.

**Messages** are JSON objects in UTF-8, each in one line that ends with `\n`. A line can be up to 16 MiB long. There are these:

| from | message |
|---|---|
| client | `{"id":1,"method":"session.list","params":{...}}`. `id` is a number or a string, and `params` may be missing |
| server | `{"id":1,"result":...}` or `{"id":1,"error":"text for people","code":"not_found"}` |
| server | `{"event":"NAME","subscription":3,"params":{...}}`, after `subscribe` |
| server | `{"call":7,"name":"f","params":{"a":1},"session":"ID"}`, after `register` |
| client | `{"call":7,"result":...}` or `{"call":7,"error":"text"}` |

Requests of one connection are carried out in their order. Those that wait for a person or a script (`app.invoke`, `tmux.send`)
don't hold up the ones after them, so answers can come in another order. A method without anything to say answers with `{}`.
A line that isn't JSON gets `{"id":null,"error":...,"code":"invalid"}`, and the connection stays.

| code | |
|---|---|
| `not_found` | there is no such session, tab, window, profile and so on |
| `invalid` | parameters that are missing or make no sense |
| `denied` | the user, or a setting, doesn't allow it |
| `unsupported` | openTerm2 doesn't have this, or not on this desktop. Methods that the server doesn't know give this too |
| `failed` | everything else |

Parameters that a method doesn't know are ignored. When a connection ends, so do its subscriptions, functions, key filters and
its transaction.

**Through the terminal.** A program on another computer has no socket. If `OPENTERM2_REMOTE` is set there, it writes the same
objects to its terminal, and gets the answers as if they were typed:

    client:  ESC ] 1337 ; Rpc=BASE64(json) ST
    server:  ESC ] 1337 ; Rpc=BASE64(json) ST

- ST is `ESC \` or BEL, and the server ends its own with `ESC \`. BASE64 is of one JSON object without a newline, in one piece
  and up to 1 MiB. Requests have a random string as `id`.
- **The first request of a session has to wait for the user's permission:** allow for this session, always for this host, or
  deny. While nobody has decided, nothing is answered. After "deny" every request gets the code `denied`.
- Events work too. Such subscriptions end with `unsubscribe`, when a new prompt begins (OSC 133 A), or when the session ends.
- Only one program at a time can read the answers of a terminal, so `it2 monitor` in the background and another `it2` get in each
  other's way there. With a socket they don't.
- `register`, `keys.filter` and `transaction.begin` are `unsupported` this way.
- `session` may be missing in a request, and is then the session that the sequence came from.

## Things and their names

Windows, tabs, sessions, tab groups, profiles and prompts have an **ID**, a string that stays the same as long as they exist and
is never used again. A session's is a UUID in capital letters. `ITERM_SESSION_ID` and `TERM_SESSION_ID` of a session are
`w0t1p2:ID`, with the numbers of its window, tab and pane at the start.

Parameters named `window`, `tab` and `session` take an ID, and also `"active"`: the window in front (or the one that was last),
its tab, and that one's pane. Without the parameter it is `"active"` too, but through the terminal the session is the one that
the request came from. The server also takes `w0t1p2:ID` for a session.

    WINDOW   {"id", "number": 0, "title", "frame": FRAME|null, "style": "normal", "fullscreen": false, "active_tab": "ID", "tabs": [TAB]}
    TAB      {"id", "title", "active_session": "ID", "root": NODE, "minimized": [SESSION], "group": GROUP|null,
              "tmux_window": "@1"|null, "tmux_connection": "NAME"|null}
    NODE     {"vertical": true, "children": [NODE|{"session": SESSION}]}. A tab with one pane has a NODE with one child.
             "vertical" means that the lines between the children are vertical, so these are beside each other
    SESSION  {"id", "name", "title", "columns", "rows", "tty", "pid", "profile": "NAME", "tab": "ID"|null, "window": "ID"|null, "buried": false}
    GROUP    {"id", "name", "color": COLOR|null, "collapsed": false}
    TREE     {"windows": [WINDOW], "buried": [SESSION], "broadcast": [["ID", ...]],
              "active": {"app": true, "window": "ID"|null, "tab": "ID"|null, "session": "ID"|null}}
    FRAME    {"x", "y", "width", "height"} in logical pixels, from the top left corner of the main screen. x and y are null on
             Wayland, where no program knows them
    COLOR    "#rrggbb" or "#rrggbbaa". The server also takes iTerm2's {"Red Component": 0.5, "Green Component", "Blue Component",
             "Alpha Component", "Color Space": "sRGB"}, but sends only the first two
    POINT    {"x": 0, "y": 0}. x is the column. y counts lines from the first one that the session ever had, so it stays right
             while the terminal scrolls
    RANGE    {"start": POINT, "end": POINT}. The end is the first cell that isn't in it
    PROMPT   {"id", "state": "editing"|"running"|"finished", "command": "ls"|null, "folder": "/"|null, "status": 0|null,
              "prompt_range": RANGE, "command_range": RANGE, "output_range": RANGE}
    STATUS   {"status", "text_color", "dot_color", "detail", "background_tasks": 0, "turn_open": true|false|null}.
             The first four are strings, or null if they aren't set

`style` is one of `normal`, `non-native full screen`, `native full screen`, `full-width top`, `full-width bottom`,
`full-height left`, `full-height right`, `bottom`, `top`, `left`, `right`, `no-title-bar`, `compact` and `accessory`.

`properties` is an object with [keys of profiles](#keys-of-profiles). A session has a copy of its profile, and what is set in the
session changes only this copy.

## Methods

`name?` is a parameter that may be missing, and `name=value` one with a usual value.

### General

| method | parameters | result |
|---|---|---|
| `hello` | `client?`, `version?` | `{"app":"openTerm2","version":"0.1.0","protocol":1,"pid":123}` |
| `subscribe` | `events`: a list of `"NAME"` or `{"event":"NAME", ...}` with [conditions](#events) | `{"subscriptions":[1,2]}`, one for each |
| `unsubscribe` | `subscriptions`: a list | `{}` |
| `register`, `unregister` | see [functions of scripts](#functions-of-scripts) | `{}` |
| `transaction.begin` | | `{}`. Until the end of the transaction the server handles nothing but this connection's requests: no output, no keys, nobody else. It ends by itself after 5 seconds |
| `transaction.end` | | `{}` |

### The app

| method | parameters | result |
|---|---|---|
| `app.list` | | TREE |
| `app.activate` | `all_windows=true`, `force=false` | `{}`. Without a token from the user a desktop may only mark the window |
| `app.hide` | | `{}`. Minimizes all windows |
| `app.quit` | `force=false`: without asking | `{}`, before it ends |
| `app.get_theme` | | `{"theme":["dark","automatic"]}`, with `light` or `dark` always in it, and maybe `automatic`, `minimal` |
| `app.set_theme` | `theme`: `light`, `dark`, `light-hc`, `dark-hc`, `automatic` or `minimal` | `{}` |
| `app.get_variable` | `name` | `{"value":...}`, null if there is none |
| `app.set_variable` | `name`, which begins with `user.`, `value`: any JSON, null if it is missing | `{}` |
| `app.invoke` | `invocation`: function calls as in iTerm2, such as `iterm2.alert(title: "x", subtitle: "", buttons: [])`; one of `session?`, `tab?`, `window?` as the place whose variables it sees, or none for the app; `timeout?` in seconds | `{"result":...}`, of the last call. Knows the [functions that are built in](#functions-that-are-built-in) and those of scripts |
| `app.notify` | `title`, `body` | `{}`. A notification of the desktop |
| `app.apply_layout` | `tabs`: `[{"tab_id","root":LAYOUT}]`, `close_sessions?`, `close_tabs?`, `close_windows?`: lists of IDs | `{}` |

LAYOUT is `{"session_id":"ID"}`, `{"new_session":{"profile":"ID","command":"..."}}` with `command` optional, or
`{"vertical":true,"children":[LAYOUT, ...]}` with two children at least, none of which has the same direction. A session may be
there once. A tab that loses a session has to be in `tabs`, unless the session is closed. All of that is checked before anything
changes, and the error says where it is wrong, like `tabs[0].root.children[1]: ...`.

### Windows

| method | parameters | result |
|---|---|---|
| `window.list` | | `{"windows":[WINDOW]}` |
| `window.create` | `profile?`: name or ID, `command?`: in place of the shell, `folder?`, `properties?` | `{"window","tab","session"}`: IDs |
| `window.close` | `window`, `force=false`: without asking | `{}`. `denied` if the user says no |
| `window.activate` | `window` | `{}` |
| `window.get_frame` | `window` | FRAME |
| `window.set_frame` | `window`, `x?`, `y?`, `width?`, `height?` | `{}`. What is missing stays. `unsupported` for x and y on Wayland |
| `window.get_fullscreen` | `window` | `{"fullscreen":false}` |
| `window.set_fullscreen` | `window`, `fullscreen`: true, false or `"toggle"` | `{}` |
| `window.set_title` | `window`, `title`: an interpolated string, empty for the usual one | `{}` |
| `window.set_tabs` | `window`, `tabs`: IDs, also of tabs in other windows | `{}`. They come first, in this order, and the window's other tabs after them. A window without tabs closes |
| `window.get_variable`, `window.set_variable` | `window`, `name`, `value` | as for the app |

### Tabs and their groups

| method | parameters | result |
|---|---|---|
| `tab.list` | `window?`: without it, of all windows | `{"tabs":[TAB]}`, each with `"window":"ID"` too |
| `tab.create` | `window`, `profile?`, `command?`, `folder?`, `index?`: 0 is the first place, `properties?`, `select=true`: show it, and bring the window to the front | `{"window","tab","session"}` |
| `tab.close` | `tab`, `force=false` | `{}` |
| `tab.activate` | `tab`, `front=true`: also brings the window to the front | `{}` |
| `tab.move` | `tab`, `index`, `window?`: another one | `{}` |
| `tab.to_window` | `tab` | `{"window":"ID"}`, of the new window |
| `tab.set_title` | `tab`, `title`: an interpolated string, empty for the usual one | `{}` |
| `tab.select_pane` | `tab`, `direction`: `left`, `right`, `above` or `below` | `{"session":"ID"}`, or null if there is none |
| `tab.set_sizes` | `tab`, `sizes`: `{"ID":{"columns":80,"rows":24}}` | `{}`. As near as the window allows |
| `tab.get_variable`, `tab.set_variable` | `tab`, `name`, `value` | as for the app |
| `tab_group.create` | `window`, `name`, `tabs`: IDs, `color?` | `{"group":GROUP}` |
| `tab_group.add` | `group`, `tab`: in the same window | `{}` |
| `tab_group.remove` | `tab`: does nothing if it is in no group | `{}` |
| `tab_group.set_name`, `tab_group.set_color` | `group`, `name` or `color` | `{}` |
| `tab_group.set_collapsed` | `group`, `collapsed` | `{"collapsed":true}`: how it is now. A group with all tabs of a window can't be collapsed |

### Sessions

All of them take `session`.

| method | more parameters | result |
|---|---|---|
| `session.list` | `format?`: an interpolated string | `{"sessions":[SESSION]}`, also the buried ones. With `format` each has `"formatted"`. This one takes no `session` |
| `session.activate` | `select_tab=true`, `front=true`: brings the window to the front | `{}`. Digs out a buried one |
| `session.send_text` | `text`, `broadcast=true`: also to those that get what is typed here | `{}`. As if it were typed, without brackets for pasting |
| `session.inject` | `data`: base64 | `{}`. As if a program had printed it |
| `session.read` | `first?`, `count?`: absolute lines, without them the screen; `cells=false` | see below |
| `session.line_info` | | `{"rows":24,"scrollback":100,"overflow":0,"first_visible":100}`. `overflow` is how many lines have been lost at the start, and the screen begins at line `overflow + scrollback` |
| `session.clear` | `scrollback=true` | `{}`. Everything but the line with the prompt, as Ctrl+Shift+K does |
| `session.copy` | | `{"text":"..."}`. Copies the selection to the clipboard |
| `session.split` | `vertical=false`, `before=false`: at the left or above, `profile?`, `command?`, `folder?`, `properties?` | `{"session":"ID"}`, the new one. Without `profile` it is that of the session |
| `session.close` | `force=false` | `{}` |
| `session.restart` | `only_if_ended=false`: then `failed` if it still runs | `{}` |
| `session.bury` | `buried=true` | `{}` |
| `session.resize` | `columns`, `rows` | `{}`. For a tab with one pane, by resizing the window |
| `session.set_name` | `name` | `{}` |
| `session.get_variable` | `name`, or `names`: a list | `{"value":...}`, or `{"values":{"NAME":...}}` |
| `session.set_variable` | `name`, `value` | `{}`. The name begins with `user.` |
| `session.get_profile` | | `{"id":"ID","name":"Default","properties":{...}}`: all of them, with the session's own changes |
| `session.set_profile` | `profile`: name or ID, or empty for the default one | `{}`. Forgets the session's own changes |
| `session.get_property` | `names`: a list of keys | `{"values":{"KEY":...}}`, null if a key isn't known |
| `session.set_property` | `properties` | `{}` |
| `session.get_status` | | STATUS |
| `session.set_status` | see below | STATUS as it is now, with `"applied":true` |
| `session.for_tmux_pane` | `socket`, `pid`, `pane`: the number, all from `TMUX` and `TMUX_PANE`. Takes no `session` | `{"session":"ID"}`, or null. The pane of a `tmux -CC` that is shown here. Through the terminal, only one of the same connection |
| `session.add_clipping` | `type`, `title`, `detail` | `{"id":"ID"}` |
| `session.list_clippings` | | `{"clippings":[{"id","type","title","detail"}]}` |
| `session.delete_clipping` | `id` | `{}` |
| `session.archive_clippings` | | `{}` |
| `session.get_note` | | `{"text":"","visible":false,"collapsed":false}` |
| `session.set_note` | `text?`, `visible?`, `collapsed?` | `{}`. What is missing stays, and an empty text removes the note |
| `session.annotate` | `range`: RANGE, `text` | `{}` |
| `session.get_coprocess` | | `{"command":null}`, or what runs |
| `session.run_coprocess` | `command` | `{"started":true}`, or false if there is one already |
| `session.stop_coprocess` | | `{"stopped":true}`, or false if there was none |

`session.read` gives

    {"first": 100, "lines": [{"text": "$ ls", "wrapped": false}], "cursor": POINT, "columns": 80, "rows": 24, "scrollback": 100, "overflow": 0}

`first` is the number of the first line in `lines`. Lines that are lost or not there yet are left out. `wrapped` means that the
line goes on in the next one. `text` has no spaces at its end. With `cells`, a line also has `"cells"`: a string for each column
up to the last one that isn't empty, and `""` for the second half of a wide letter.

`session.set_status` takes `status`, `text_color`, `dot_color`, `detail`, `agent`, `background_tasks` or
`background_tasks_delta`, `turn_open`, `progress` (`running` or `stopped`), `expires_on` (`progress-end`), `then_status`,
`then_text_color`, `then_dot_color`, `then_detail`, `if_turn_open` and `if_background_tasks`. All may be missing, and an empty
string clears a field. With one of the last two, and another value than the present one, nothing changes and `applied` is false.
It is the same status that OSC 21337 and OSC 7501 set. It expires three seconds after the progress of OSC 9;4 ended, unless it
was set again by then or there are background tasks, and the `then_` values take its place, or nothing. The count never goes
below 0. A key press turns `done` and `error` into `idle`.

### Selections and prompts

| method | parameters | result |
|---|---|---|
| `selection.get` | `session` | `{"selections":[SELECTION],"text":"..."}`, both empty without a selection |
| `selection.set` | `session`, `selections` | `{}` |
| `selection.text` | `session`, `selections` | `{"text":"..."}`, of these selections, with a newline between them |
| `prompt.list` | `session`, `first?`, `last?`: IDs, both are in the result | `{"prompts":["ID"]}`, the oldest first |
| `prompt.get` | `session`, `id?`: without it, the last one | `{"prompt":PROMPT}`, or null |

SELECTION is `{"range":RANGE,"mode":"character","columns":{"first":0,"count":10}|null,"connected":false}`. `mode` is `character`,
`word`, `line`, `smart`, `box` or `whole_line`. `columns` are the only ones that count, for a block. `connected` means that there
is no newline before the next selection.

### Profiles, colours and preferences

| method | parameters | result |
|---|---|---|
| `profile.list` | `ids?`: also names, `names?`: only these keys | `{"profiles":[{"id","name","is_default","properties"}]}` |
| `profile.set` | `profile`: ID or name, `properties` | `{}`. For all sessions with this profile that haven't changed the same key |
| `profile.create` | `name`, `copy?`: ID or name of another one, `properties?` | `{"id":"ID"}` |
| `profile.delete` | `profile` | `{}` |
| `profile.make_default` | `profile` | `{}` |
| `color_preset.list` | | `{"presets":["Dark Background", ...]}` |
| `color_preset.get` | `name` | `{"name","colors":{"Foreground Color":COLOR, ...}}`, or `not_found` |
| `preferences.get` | `keys` | `{"values":{"KEY":...}}`, null if a key isn't known |
| `preferences.set` | `values`: `{"KEY":...}`, null for the usual value | `{}` |

### Arrangements, broadcasting, menus and keys

| method | parameters | result |
|---|---|---|
| `arrangement.list` | | `{"arrangements":["NAME"]}` |
| `arrangement.save` | `name`, `window?`: only this one, otherwise all | `{}` |
| `arrangement.restore` | `name`, `window?`: as tabs in this one, otherwise as new windows | `{}` |
| `arrangement.delete` | `name` | `{}` |
| `broadcast.get` | | `{"domains":[["ID", ...]]}`. What is typed in a session goes to all others in its list |
| `broadcast.set` | `domains` | `{}`. Each session can be in one list only |
| `menu.list` | | `{"items":[{"id":"Shell/New Tab","enabled":true,"checked":false}]}` |
| `menu.select` | `item` | `{}`, or `failed` if it can't be chosen now |
| `menu.state` | `item` | `{"checked":false,"enabled":true}` |
| `keys.filter` | `patterns`: `[PATTERN]`, `session?`: without it, all | `{"filter":1}`. openTerm2 and the program in the terminal don't get these keys any more, but the event `keystroke` still comes |
| `keys.unfilter` | `filter` | `{}` |

An item of a menu is its path, such as `Shell/Split Vertically`, or only its last part if there is just one with that name.
Capital letters and `…` don't matter.

PATTERN is `{"required":[MODIFIER],"forbidden":[MODIFIER],"characters":["a"],"plain":["a"],"keycodes":[0]}`. It fits a key if it
has all modifiers in `required`, none in `forbidden`, and one of the three lists has the key. MODIFIER is `control`, `alt`,
`super`, `shift`, `function` or `numpad`. `keycodes` are iTerm2's (those of a Mac's keyboard), so that scripts for it work. The
table is in `python/openterm2/keyboard.py`.

### tmux, tools and the status bar

| method | parameters | result |
|---|---|---|
| `tmux.list` | | `{"connections":[{"id":"NAME","session":"ID"}]}`, with the session where `tmux -CC` runs |
| `tmux.send` | `connection`, `command`, `timeout?` | `{"output":"..."}`, without the last newline. `failed` with tmux's message if the command fails |
| `tmux.create_window` | `connection`, `window?`: for a tab in this one | `{"window","tab","session"}` |
| `tmux.set_window_visible` | `connection`, `tmux_window`: like `@1`, `visible` | `{}` |
| `tool.register` | `name`, `id`, `url`, `reveal=false`: show it if there is one with this ID already | `{}`. A page in the toolbelt |
| `status_bar.popover` | `id`: of the component, `session`, `html`, `width`, `height` | `{}` |
| `status_bar.set_unread` | `id`, `count`, `session?`: without it, everywhere | `{}` |

## Events

`subscribe` takes a name, or an object with conditions. `session` in a condition is an ID, `"active"` for the one that is active
at the time, or `"all"`, which is the same as leaving it out. Sessions that come later count too.

| event | conditions | `params` |
|---|---|---|
| `session.new` | | `{"session":"ID"}` |
| `session.end` | | `{"session":"ID"}`, when the user can't take it back any more |
| `layout` | | TREE. When windows, tabs, panes or groups come, go, move or change their size, or a session is buried or dug out |
| `focus` | | one of `{"app":true}`, `{"window":"ID","reason":"key"}`, `{"tab":"ID"}` and `{"session":"ID"}`. `reason` is `key` when it gets the keyboard, `current` when something else of openTerm2 has it, and `resigned` |
| `broadcast` | | `{"domains":[["ID", ...]]}` |
| `variable` | `scope`: `session`, `tab`, `window` or `app`; `name`; `id`: of the session, tab or window, `"active"` or `"all"`, and nothing for the app | `{"scope","id","name","value"}`, only when the value has changed. `name` can be a path like `tab.title` |
| `prompt` | `session`, `kinds`: some of `prompt`, `command` and `end`, otherwise all | `{"session","kind":"prompt","prompt":PROMPT}`, `{"session","kind":"command","id":"ID","command":"ls"}` or `{"session","kind":"end","id":"ID","status":0}` |
| `screen` | `session` | `{"session":"ID"}`. Something on the screen has changed. At most 60 times a second for each session, and not again before the client has asked for `session.read` or 100 ms have gone by |
| `keystroke` | `session`, `advanced=false`: also keys that are let go, and modifiers alone | `{"session","kind":"down","characters":"A","plain":"a","keycode":0,"modifiers":["shift"]}`. `kind` is `down`, `up` or `flags`. `plain` is without all modifiers but Shift |
| `custom` | `session`, `id`: the secret | `{"session","id":"SECRET","text":"..."}`, for OSC 1337 ; Custom=id=SECRET:TEXT |

## Functions of scripts

`register` makes a function that keys, triggers, badges and `app.invoke` can call.

| parameter | |
|---|---|
| `name` | letters, digits and `_`. With the names of the parameters it has to be unique, or the older one goes away |
| `parameters` | their names. Whoever calls the function has to give all those that aren't in `defaults` |
| `defaults` | `{"session_id":"id","n":"1"}`: paths to variables of the place where the function is called, or other expressions. The server works them out for each call that doesn't give the parameter. A `?` at the end of a path allows it to be missing, and then it is null |
| `timeout` | seconds until openTerm2 gives up, 5 if it is missing |
| `role` | `function`, which is the usual one, `title`, `status_bar` or `menu` |
| `title`, `id` | what the user sees in the settings or the menu, and a unique name like `com.example.clock`. For the last three roles |
| `component` | for `status_bar`: `{"description","details","exemplar","cadence":1.0|null,"knobs":[KNOB],"icons":[{"scale":2,"data":"BASE64 of a PNG"}],"format":"text"|"html"}` |
| `on_click` | for `status_bar`: the name of a function with the parameter `session_id` that a click calls |

`unregister` takes `name`. The server calls the function with

    {"call": 7, "name": "f", "params": {"a": 1}, "session": "ID", "tab": "ID", "window": "ID"}

where the last three are null if it is called somewhere without them. `title` and `status_bar` functions are called again whenever
a variable in `defaults` changes, and those of the status bar also every `cadence` seconds. A title function gives a string. One
of the status bar gives a string or a list of them, of which the longest that has room is shown, and gets the values of its knobs
in the parameter `knobs`. The result of a `menu` function doesn't matter.

KNOB is `{"kind":"checkbox"|"string"|"number"|"color","name":"Show seconds","key":"seconds","value":...,"placeholder":"..."}`.

### Functions that are built in

`app.invoke` needs all functions in the documentation of iTerm2, "Built-in Functions", by the same names. The Python package
uses these:

| function | result |
|---|---|
| `iterm2.alert(title, subtitle, buttons, window_id)` | 1000 for the first button, 1001 for the second and so on |
| `iterm2.get_string(title, subtitle, placeholder, defaultValue, window_id)` | what was typed, or null |
| `iterm2.get_poly_modal_alert(title, subtitle, buttons, checkboxes, checkboxDefaults, comboboxItems, comboboxDefault, textFieldParams, width, window_id)` | `{"button","tf_text","checks","combo"}` |
| `iterm2.move_session_beside(session, destination, side)` | null. `side` is `left`, `right`, `above` or `below` |
| `iterm2.open_panel(...)`, `iterm2.save_panel(...)` | the paths, or null. Only scripts call these |

`window_id` is left out if the question belongs to no window. Strings in a call are written as in JSON, and `\(` begins an
expression, so clients write a plain `\(` as `\\(`.

## Keys of profiles

`properties` have iTerm2's names, those of its exported profiles, and also the names in openTerm2's settings file, like
`cursor_shape`. This is how they belong together:

| key | value | setting |
|---|---|---|
| `Name` | a string | the profile's name |
| `Guid` | a string | its ID. Can't be set |
| `Custom Command` | `"No"`, `"Yes"` or `"Custom Shell"` | `start`: `login`, `command`, `custom` |
| `Command` | a string | `command`, or `shell` with `"Custom Shell"` |
| `Custom Directory` | `"No"`, `"Yes"` or `"Recycle"` | `start_in`: `home`, `folder`, `reuse` |
| `Working Directory` | a string | `folder` |
| `Initial Text` | a string | `send_text` |
| `Load Shell Integration Automatically` | a boolean | `shell_integration` |
| `Allow Title Setting` | a boolean | `change_title` |
| `Foreground Color`, `Background Color`, `Cursor Color`, `Selection Color`, `Ansi 0 Color` to `Ansi 15 Color` | COLOR | `foreground`, `background`, `cursor`, `selection_background`, `color0` to `color15` |
| `Use Separate Colors for Light and Dark Mode` | a boolean | `separate_colors` |
| `Use Bright Bold` | a boolean | `bold_bright` |
| `Minimum Contrast` | 0 to 1 | `contrast`, 0 to 100 |
| `Normal Font` | `"NAME SIZE"`, such as `"JetBrains Mono 13"` | `font` and `size` |
| `Horizontal Spacing`, `Vertical Spacing` | 1.0 is the usual one | `column_width`, `line_height`, in percent |
| `Cursor Type` | 0 underline, 1 vertical bar, 2 box | `cursor_shape`: `underline`, `bar`, `box` |
| `Blinking Cursor` | a boolean | `cursor_blink` |
| `Use Bold Font`, `Use Italic Font` | booleans | `bold_font`, `italic` |
| `Transparency` | 0 to 1 | 1 - `opacity` |
| `Only The Default BG Color Uses Transparency` | a boolean | `keep_opaque` |
| `Blur` | a boolean | `blur` |
| `Columns`, `Rows` | numbers | `columns`, `rows` |
| `Scrollback Lines`, `Unlimited Scrollback` | a number, a boolean | `scrollback`, `unlimited_scrollback` |
| `Terminal Type` | a string | `term` |
| `Mouse Reporting` | a boolean | `mouse_reporting` |
| `Silence Bell`, `Visual Bell` | booleans | `silence_bell`, `visual_bell` |
| `Send Terminal Generated Alerts` | a boolean | `alerts` |
| `Show Mark Indicators` | a boolean | `marks` |
| `Close Sessions On End` | a boolean | `after_end`: `close`, `keep` |
| `Prompt Before Closing 2` | 0 never, 1 always, 2 if there are other jobs | `confirm_close`: `never`, `always`, `jobs` |
| `Automatically Log`, `Log Directory` | a boolean, a string | `log`, `log_folder` |
| `Use Tab Color`, `Tab Color` | a boolean, COLOR | of the session only |
| `Badge Text` | an interpolated string | of the session, if there is no setting |

All other keys of iTerm2 have no setting here yet. The server keeps them with the session or profile, gives them back, and
otherwise does nothing, so that scripts go on. Colours also have forms for light and dark mode, `Background Color (Light)` and
`Background Color (Dark)`, that count if `Use Separate Colors for Light and Dark Mode` is on.

## Preferences

`preferences.get` and `.set` take the names in the first part of the settings file, like `copy_on_select`, and these of iTerm2:

| key | setting |
|---|---|
| `CopySelection` | `copy_on_select` |
| `CopyLastNewline` | `copy_newline` |
| `AllowClipboardAccess` | `clipboard_access` |
| `TripleClickSelectsFullWrappedLines` | `wrapped_lines` |
| `WordCharacters` | `word_characters` |
| `HideTab` | not `tab_bar_always` |
| `HideTabNumber` | not `tab_numbers` |
| `ShowNewOutputIndicator` | `tab_news` |
| `DimInactiveSplitPanes` | `dim_panes` |
| `DimBackgroundWindows` | `dim_windows` |
| `DimOnlyText` | `dim_text_only` |
| `SplitPaneDimmingAmount` | `dim_amount` / 100 |
| `FocusFollowsMouse` | `focus_follows_mouse` |
| `IRMemory` | `replay_memory` |
| `CommandSelection` | `open_links` |
| `OnlyWhenMoreTabs` | `confirm_close_many` |
| `OpenArrangementAtStartup` | `startup` is `arrangement` |
| `TabStyleWithAutomaticOption` | `appearance`: 0 `light`, 1 `dark`, 4 is empty |
| `SwitchTabModifier` | `tab_select_key`: 5 `alt`, 1 `ctrl`, 9 `none` |

Others are kept, and have no effect.

## What the terminal has to do for the shells

DATA is the folder with `shell/`, `utilities/` and `python/`, which is `OPENTERM2_DATA` for openTerm2 itself.

### The environment of every session

| variable | |
|---|---|
| `TERM_PROGRAM`, `TERM_PROGRAM_VERSION` | `openTerm2` and its version |
| `LC_TERMINAL`, `LC_TERMINAL_VERSION` | the same. Many servers let `LC_*` through |
| `ITERM_SESSION_ID`, `TERM_SESSION_ID` | `w0t1p2:ID` |
| `ITERM_PROFILE` | the name of the profile, for `it2profile -r` |
| `COLORTERM` | `truecolor` |
| `OPENTERM2_SOCKET` | the path of the socket |
| `PATH` | with `DATA/utilities` at the end |
| `PYTHONPATH` | with `DATA/python` at the end, only for scripts that openTerm2 starts itself. Others can set it |

### Loading the scripts

Only if the profile has `shell_integration` on, and runs a shell and not a command. Whatever the terminal changes here, the
script puts back before your own files run, so programs in the shell don't see it.

| shell | arguments | variables |
|---|---|---|
| bash | `--rcfile DATA/shell/integration.bash` | `OPENTERM2_BASH=1`, or `login` for a login shell. `--login` must not be there, since bash would leave out the file |
| zsh | as usual, also `-l` | `ZDOTDIR=DATA/shell/zsh`, and `OPENTERM2_ZDOTDIR` with the old `ZDOTDIR`, only if there was one |
| fish 3.1 and later | as usual | `XDG_DATA_DIRS=DATA/shell:OLD`, where OLD is `/usr/local/share:/usr/share` if it was empty, and `OPENTERM2_DATA_DIRS` with the old value, which may be empty |
| nu 0.100 and later | as usual | the same two as for fish |
| tcsh | as usual, also `-l` | `HOME=DATA/shell/tcsh`, and `OPENTERM2_HOME` with the real one |
| xonsh | as usual | `XONSHRC_DIR=OLD:DATA/shell/xonsh`, where OLD is `/etc/xonsh/rc.d:CONFIG/xonsh/rc.d` if it was empty and CONFIG is `$XDG_CONFIG_HOME` or `~/.config`, and `OPENTERM2_XONSHRC_DIR` with the old value, which may be empty |

`csh` is often tcsh by another name, and then the same works. Other shells start without a script.

### What the scripts send

At each prompt, in this order, where ST may be BEL:

    OSC 133 ; D ; STATUS ST                    the command has ended. Not after an empty line or Ctrl+C
    OSC 1337 ; RemoteHost=USER@HOST ST
    OSC 1337 ; CurrentDir=PATH ST              without control letters, so it can differ from the real name
    OSC 7 ; file://HOST/PATH ST                with %XX, and exact. This one counts
    OSC 1337 ; SetUserVar=NAME=BASE64 ST       those of the user's iterm2_print_user_vars
    OSC 133 ; A ST   the prompt   OSC 133 ; B ST
    OSC 133 ; P ; k=r ST   a right prompt      OSC 133 ; B ST
    OSC 133 ; P ; k=s ST   a second prompt     OSC 133 ; B ST

and after Return:

    OSC 1337 ; CommandLine=BASE64 ST           what was typed, in UTF-8, with its newlines
    OSC 133 ; C ST                             here the output begins

and once at the start `OSC 1337 ; ShellIntegrationVersion=1;NAME ST`, with bash, zsh, fish, tcsh, nu or xonsh as NAME.

**The terminal has to take these as they come:**

- `A` and `N` can have more fields: `A;k=i;click_events=1;redraw=0`. With `k=s`, `k=c` or `k=r` it is a second or a right prompt,
  just as with `P`, and begins no new command. nu writes `A;k=s`.
- `P` without `k`, or with `k=i`, draws the same prompt again. So does another `A` without `C` since the last one: shells send it
  after a change of the window's size, or when a prompt changes while someone types. It is no new prompt, but its place may be
  another one.
- `B` ends the prompt that began last. After `k=s` or `k=r` the typed text goes on, and doesn't begin here. More than one `B` in a
  row is fine.
- What was typed is `CommandLine` if there is one between `B` and `D`. fish 4 and powerlevel10k send it, or a second `C`, after the
  first `C`. Without one it is the text on the screen from `B` to `C`, without the second and right prompts. bash leaves it out if
  the line isn't new in its history: the same command again, one with a space before it, or one in `HISTIGNORE`. A command that
  begins with a space shouldn't be saved.
- `C` without a command, which nu sends after an empty line, begins nothing if the next one is `A`. `D` without a `C` before it,
  which nu sends after Ctrl+C, is no command either.
- `C;cmdline_url=...` and `D` without a status, which is 0, are possible.
- zsh writes its mark for a missing newline, an inverse `%` and spaces up to the edge, before `D`, so these are at the end of the
  output. bash, tcsh and xonsh write it after `D`, and fish and nu do it in their own way.
- The first lines of a prompt may be empty, as with starship. The mark looks better beside the first one that isn't.
- PATH is a folder of this computer only if HOST is its name.
- Values from `SetUserVar` can end with a newline (tcsh), which doesn't belong to them.

In tmux the scripts send the same. `tmux -CC` hands all of it on, and plain tmux drops it. In GNU screen, and with `TERM=dumb` or
`linux`, they do nothing, unless `ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX` is set.

## Sequences that the utilities send

These are iTerm2's, as in its documentation. In plain tmux each comes in an envelope, `ESC P tmux; ... ESC \` with every ESC in it
doubled, which tmux takes off if `allow-passthrough` is on. The terminal never sees the envelope, but taking it off itself as
well does no harm.

| utility | sequence, OSC 1337 if nothing else is there |
|---|---|
| imgcat, imgls, it2cat, divider | `File=KEY=VALUE;...:BASE64`, or `MultipartFile=KEY=VALUE;...`, `FilePart=BASE64` with up to 64 KiB, and `FileEnd`. Keys: `name` (base64), `size`, `width`, `height`, `preserveAspectRatio`, `inline=1`, `type`, `mode=wide` |
| it2dl | the same with `inline=0`. The terminal asks where to put it |
| it2ul | `RequestUpload=format=tgz`. The terminal types `ok` and a newline, then a tar.gz in base64, in lines of up to 1000 letters, and **an empty line at the end**. Or `abort` and a newline |
| it2copy | `Copy=:BASE64` |
| it2getvar, it2profile -g | `ReportVariable=BASE64`, and the terminal answers with `OSC 1337 ; ReportVariable=BASE64 ST` |
| it2check | `CSI > q` and `CSI 5 n`. The answer to the first has `openTerm2` or `iTerm2` after `ESC P > \|` |
| it2attention | `RequestAttention=yes`, `no`, `once` or `fireworks` |
| it2profile | `SetProfile=NAME`, empty for the default one |
| it2setcolor | `SetColors=NAME=COLOR`, `SetColors=preset=NAME`, `SetColors=tab=default` |
| it2setkeylabel | `SetKeyLabel=F1=TEXT`, `PushKeyLabels`, `PushKeyLabels=NAME`, `PopKeyLabels`, `PopKeyLabels=NAME` |
| it2universion | `UnicodeVersion=9`, `UnicodeVersion=push`, `UnicodeVersion=push NAME`, and with `pop` |
| it2git | `SetUserVar=NAME=BASE64` for `gitBranch`, `gitDirty` (`dirty` or `clean`), `gitPushCount`, `gitPullCount`, `gitFilesChanged`, `gitFilesAdded`, `gitFilesDeleted`, `gitLinesAdded`, `gitLinesDeleted` and `gitState`, all empty outside of a repository |
| it2 | `Rpc=BASE64`, only on another computer |
