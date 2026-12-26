# Splits, tabs and typing, by the desktop's shortcuts.
source "$root/tests/lib.sh"
start --folder=/usr/share
type_in "echo one:\$PWD > $OT_TEMP/a"
check_file "types into the shell" "$OT_TEMP/a" "one:/usr/share"
type_in "cd /usr/lib"
say "key 64 64"; sleep 0.7                      # ⌘D
type_in "echo two:\$PWD:\$(tput cols) > $OT_TEMP/b"; until_ok [ -s "$OT_TEMP/b" ]
check "a split starts in the same folder" "$(cut -d: -f1,2 "$OT_TEMP/b")" "two:/usr/lib"
check "a split has half of the width" "$([ "$(cut -d: -f3 "$OT_TEMP/b")" -lt 52 ] && echo yes)" yes
say "key 44 65"; sleep 0.7                      # ⇧⌘D
type_in "ls --color=always / | head -20"
shot panes
say "key 5b 64"; sleep 0.2                      # ⌘[
type_in "tty > $OT_TEMP/c"
say "key 5d 64"; sleep 0.2                      # ⌘]
type_in "tty > $OT_TEMP/d"; until_ok [ -s "$OT_TEMP/d" ]
check "panes are different terminals" "$(cmp -s "$OT_TEMP/c" "$OT_TEMP/d" || echo yes)" yes
say "key 74 64"; sleep 0.7                      # ⌘T
type_in "echo tab:\$PWD > $OT_TEMP/e"
check_file "a tab opens" "$OT_TEMP/e" "tab:/usr/lib"
say "key 74 64"; sleep 0.6; type_in "sleep 100"
shot tabs
say "key 31 64"; sleep 0.3; shot first-tab      # ⌘1
check "terminals" "$(pgrep -P $app | wc -l)" 5
type_in "exit"; until_ok shells bash 4
check "exit closes a pane" "$(pgrep -P $app | wc -l)" 4
alive
