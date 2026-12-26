# Helpers for the scripts that tests/session.sh runs. They wait for something to happen, and no longer than they have to.
# Waits until a command succeeds, for 5 seconds at most.
until_ok() { local _; for _ in $(seq 100); do "$@" 2>/dev/null && return 0; sleep 0.05; done; return 1; }
# Types a line, by pasting it: ⌘V goes through the desktop, its menu and the bus to the app.
type_in() { printf '%s\n' "$1" | wl-copy; sleep 0.12; say "key ${PASTE:-76 64}"; sleep 0.15; }
# Pasted lines that end with a newline would bring up a question, and here they are what is typed.
start() { "$root/bin/openterm2" --set=warn_newline=no --set=warn_lines=no "$@" 2> "$OT_TEMP/app.log" & app=$!; until_ok pgrep -P $app > /dev/null; sleep ${SETTLE:-0.6}; }
# Whether a file has this line: check_file NAME FILE LINE
check_file() { until_ok grep -qxF -- "$3" "$2"; check "$1" "$(cat "$2" 2>/dev/null)" "$3"; }
shells() { [ "$(pgrep -P $app -x "${1:-bash}" | wc -l)" = "$2" ]; }
alive() { check "still running" "$(kill -0 $app 2>/dev/null && echo yes)" yes; cat "$OT_TEMP/app.log"; }
