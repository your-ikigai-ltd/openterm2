# The keyboard, the pointer and the clipboard in the toolkit that KIT names. Cascabel sends ⇧⌘ and a letter that isn't in
# the app's menus as Control, Shift and that letter, which is how these are typed.
source "$root/tests/lib.sh"
export OPENTERM2_UI=$KIT QT_QPA_PLATFORM=wayland GDK_BACKEND=wayland
PASTE='56 65' SETTLE=1.5
# With a font of a known size, since the desktop has its own.
start --set="font=SF Mono" --set=size=13 --folder=/usr/share
type_in "echo one:\$PWD > $OT_TEMP/a"
check_file "$KIT: pastes and runs" "$OT_TEMP/a" "one:/usr/share"
type_in "clear; echo selectable-word"
shot "$KIT-shell"
start_x=${START_X:-420} y=${START_Y:-196}
say "move $start_x $y" "button 272 1" "button 272 0" "button 272 1" "button 272 0"; sleep 0.4
check "$KIT: a double click selects a word" "$(timeout 2 wl-paste -p -n)" "selectable-word"
say "key 44 65"; sleep 0.8                     # ⌃⇧D
type_in "echo two:\$(tput cols) > $OT_TEMP/b"; until_ok [ -s "$OT_TEMP/b" ]
check "$KIT: splits" "$([ "$(cut -d: -f2 "$OT_TEMP/b" 2>/dev/null || echo 99)" -lt 60 ] && echo yes)" yes
say "key 54 65"; sleep 0.8                     # ⌃⇧T
type_in "echo three > $OT_TEMP/c"
check_file "$KIT: opens a tab" "$OT_TEMP/c" three
shot "$KIT-tabs"
type_in "sleep 100 & exit"; until_ok shells bash 2
check "$KIT: closes with the shell, not with its jobs" "$(pgrep -P $app -x bash | wc -l)" 2
alive | grep -v -E 'AT-SPI|atk-bridge|a11y|^$'
