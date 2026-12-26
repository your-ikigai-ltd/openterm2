# What letters, lines, colours, emoji and images look like.
source "$root/tests/lib.sh"
start -e "$root/tests/demo.sh" "$root"
sleep 0.8; shot drawing
alive
