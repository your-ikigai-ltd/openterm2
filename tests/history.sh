# Searching, marks and instant replay.
source "$root/tests/lib.sh"
start --folder=/usr/share
type_in "for i in \$(seq 200); do echo \"line \$i of a long story\"; done"
type_in "false"; type_in "echo done"
say "key 66 64"; type_in "line 77"; shot find   # ⌘F
click 1184 207; sleep 0.1                       # Its cross.
type_in "for i in 1 2 3 4 5 6 7 8; do clear; echo \"frame \$i\"; sleep 0.1; done"; sleep 1
say "key 62 72"                                 # ⌥⌘B
say "move 1104 642" "button 272 1" "move 1000 642" "move 1050 642" "button 272 0"; sleep 0.2; shot replay
alive
