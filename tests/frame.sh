# The title bar that is also the bar with the tabs, in Cascabel. The window is in the middle, 388 from the left and 148 down.
source "$root/tests/lib.sh"
set_to() { printf '%s\n' "$@" > "$XDG_CONFIG_HOME/openterm2/config"; sleep 1; }
it2() { OPENTERM2_SOCKET=$(ls "$XDG_RUNTIME_DIR"/openterm2/*.sock | head -1) python3 "$root/utilities/it2" "$@"; }
tabs() { it2 call app.list | python3 -c 'import json, sys; print(sum(len(it["tabs"]) for it in json.load(sys.stdin)["windows"]))'; }
size() { rm -f "$OT_TEMP/size"; type_in "clear; stty size > $OT_TEMP/size"; until_ok test -s "$OT_TEMP/size"; cat "$OT_TEMP/size"; }
set_to "title_bar = compact"
start --folder=/usr/share; sleep 0.6; shot frame-single; first=$(size)
say "key 74 64"; sleep 0.8; check "a second tab" "$(tabs)" 2; shot frame-tabs                  # ⌘T
check "it takes no room" "$(size)" "$first"
click 452 166; sleep 0.9; large=$(size); shot frame-large
check "the green button makes the window larger" "$([ "${large#* }" -gt "${first#* }" ] && echo yes)" yes
say "move 800 700"; set_to "title_bar = minimal" "background = #1d2b3a"; shot frame-minimal
set_to "title_bar = regular"; shot frame-regular
set_to "title_bar = compact" "tab_bar_place = bottom"; shot frame-below
type_in "echo typed > $OT_TEMP/a"; check_file "the keyboard is still there after all of them" "$OT_TEMP/a" typed
alive
