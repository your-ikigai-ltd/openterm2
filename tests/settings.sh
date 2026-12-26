# The settings window that the core draws, in Cascabel. Places are in the window, whose top left corner is at 321, 138.
source "$root/tests/lib.sh"
conf=$XDG_CONFIG_HOME/openterm2/config
at() { click $((321 + $1)) $((138 + $2)); sleep ${3:-0.2}; }
enter() { say "press 28 0"; sleep 0.2; }
field() { at "$1" "$2"; printf '%s' "$3" | wl-copy; sleep 0.12; say "key 76 64"; sleep 0.15; enter; }   # ⌘V
saved() { until_ok grep -qxF -- "$2" "$conf"; check "$1" "$(grep -xF -- "$2" "$conf" 2>/dev/null)" "$2"; }
find_it() { field 890 36 "$1"; }
pixel() { grim -g "$1,$2 1x1" -t ppm - | tail -c 3 | od -An -tx1 | tr -d ' '; }
start --folder=/usr/share
say "key 2c 64"; sleep 0.8                                                   # ⌘,
find_it "blinking cursor"; shot settings-text
at 281 204; saved "a check box" "cursor_blink = yes"
find_it "foreground"; at 745 332; shot settings-presets
at 745 352; saved "a preset" "colors = Dracula"
at 393 272; shot settings-picker
field 430 488 "#102030"; saved "a colour" "background = #102030"
find_it "new tab"; shot settings-keys; at 138 472; say "key 79 64"; sleep 0.3  # ⌘Y
saved "a shortcut" "mac.new_tab = Super+Y"
at 203 36; at 32 670; saved "another profile" "[New Profile]"
at 373 104; field 680 174 "Server"; saved "its name" "[Server]"; shot settings-profile
at 432 36; field 565 440 "Work"; check "saves the windows" "$(ls "$XDG_CONFIG_HOME/openterm2/arrangements")" Work; shot settings-arrangements
say "press 1 0"; sleep 0.5; shot settings-after                              # Escape
type_in "echo here > $OT_TEMP/a"; check_file "the terminal has the keyboard again" "$OT_TEMP/a" here
say "key 79 64"; until_ok shells bash 2; check "the new shortcut opens a tab" "$(pgrep -P $app -x bash | wc -l)" 2
say "key 2c 64"; sleep 0.6; say "key 77 64"; sleep 0.4; check "⌘W closes the settings and no terminal" "$(pgrep -P $app -x bash | wc -l)" 2
alive
