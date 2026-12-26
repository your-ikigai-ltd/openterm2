# Panels that the core draws, in Cascabel. Places are in the window, whose top left corner is found from its size.
source "$root/tests/lib.sh"
it2() { OPENTERM2_SOCKET=$(ls "$XDG_RUNTIME_DIR"/openterm2/*.sock | head -1) python3 "$root/utilities/it2" "$@"; }
menu() { it2 call menu.select "{\"item\": \"$1\"}" > /dev/null || echo "FAIL menu $1"; sleep 0.5; }
text() { printf '%s' "$1" | wl-copy; sleep 0.12; say "key 76 64"; sleep 0.2; }                # ⌘V
escape() { say "press 1 0"; sleep 0.3; }
start --folder=/usr/share
type_in "echo hello; false"; sleep 0.4
menu "Find…"; text "hel"; shot sheet-find; escape
type_in "echo again > $OT_TEMP/a"; check_file "Escape gives the keyboard back" "$OT_TEMP/a" again
menu "Open Quickly…"; shot sheet-quickly; escape
menu "Show Composer"; text "echo composed > $OT_TEMP/b"; shot sheet-composer; say "press 28 1"; sleep 0.3
check_file "the composer sends its text, and closes" "$OT_TEMP/b" composed
menu "Password Manager"; shot sheet-passwords; escape
menu "Show Toolbelt"; shot sheet-toolbelt
type_in "stty size > $OT_TEMP/c"; until_ok test -s "$OT_TEMP/c"; echo "with the toolbelt: $(cat "$OT_TEMP/c")"
menu "Show Toolbelt"; type_in "stty size > $OT_TEMP/d"; until_ok test -s "$OT_TEMP/d"; echo "without it: $(cat "$OT_TEMP/d")"
check "the toolbelt takes room" "$([ "$(cut -d' ' -f2 "$OT_TEMP/c")" -lt "$(cut -d' ' -f2 "$OT_TEMP/d")" ] && echo yes)" yes
say "move 800 600" "button 273 1" "button 273 0"; sleep 0.4; shot sheet-context; escape
menu "Edit Triggers"; shot sheet-triggers; say "key 77 64"; sleep 0.3
menu "Cockpit"; shot sheet-cockpit; say "key 77 64"; sleep 0.3
menu "Advanced Paste…"; shot sheet-paste; escape
type_in "echo last > $OT_TEMP/e"; check_file "the keyboard is back after all of them" "$OT_TEMP/e" last
alive
# A shortcut of the desktop runs this, since Cascabel has no other way to give an app a key that works everywhere.
printf '[Drop]\nhotkey_window = yes\nbackground = #204060\n' >> "$XDG_CONFIG_HOME/openterm2/config"; sleep 0.6
"$root/bin/openterm2" --toggle=Drop; sleep 0.8; shot sheet-hotkey
type_in "echo dropped > $OT_TEMP/f"; check_file "the hotkey window opens and has the keyboard" "$OT_TEMP/f" dropped
"$root/bin/openterm2" --toggle=Drop; sleep 0.6; type_in "echo first > $OT_TEMP/g"; check_file "it goes away, and the first window has the keyboard" "$OT_TEMP/g" first
"$root/bin/openterm2" --toggle=Drop; sleep 0.6; shot sheet-hotkey-again
type_in "echo second > $OT_TEMP/h"; check_file "it comes back" "$OT_TEMP/h" second
alive
