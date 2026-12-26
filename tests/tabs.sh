# The keyboard goes through tabs, in Cascabel.
source "$root/tests/lib.sh"
where() { n=$((${n:-0} + 1)); type_in "pwd > $OT_TEMP/w$n"; check_file "$1" "$OT_TEMP/w$n" "$2"; }
start --folder=/usr/share; sleep 0.6
for it in /etc /var; do say "key 74 64"; sleep 0.8; type_in "cd $it; clear"; done                  # ⌘T
say "press 105 64"; sleep 0.3; where "⌘←: the tab before" /etc
say "press 106 64"; sleep 0.3; where "⌘→: the next one" /var
say "key 7b 65"; sleep 0.3; where "⌘⇧[" /etc
say "key 7d 65"; sleep 0.3; where "⌘⇧]" /var
say "key 31 64"; sleep 0.3; where "⌘1" /usr/share
say "press 15 4"; sleep 0.5; where "Control and Tab: the one from before" /var
alive
