# How terminals end.
source "$root/tests/lib.sh"
"$root/bin/openterm2" -e sh -c 'echo first words; exit 3' & one=$!
sleep 1.3; shot ended
check "a command that fails at once stays" "$(kill -0 $one 2>/dev/null && echo yes)" yes
check "no zombies" "$(pgrep -P $one | wc -l)" 0
kill $one; sleep 0.3
start; type_in "exit"; sleep 0.6
check "the app ends with its last terminal" "$(kill -0 $app 2>/dev/null || echo yes)" yes
start; type_in "sleep 100"; say "key 77 64"; sleep 0.5; shot question     # ⌘W
check "asks before it ends a program" "$(kill -0 $app 2>/dev/null && echo yes)" yes
