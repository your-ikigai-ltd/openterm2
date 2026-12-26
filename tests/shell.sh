#!/bin/bash
# Checks what each shell tells openTerm2: tests/shell.sh [NAME[=PATH]...]. NAME is bash, zsh, fish, tcsh, nu, xonsh or tmux, and
# without one it is those that are installed. ROOT is a folder with unpacked packages (dpkg -x) to look into as well.
# Every shell has a home folder of its own that is thrown away, so your files and your history stay as they are.
cd "$(dirname "$0")/.." || exit; temp=$(mktemp -d); trap 'rm -rf "$temp"' EXIT; failed=0; jobs=()
if [ -n "${ROOT:-}" ]; then
  PATH=$PATH:$ROOT/usr/bin
  export LD_LIBRARY_PATH=$ROOT/usr/lib/$(uname -m)-linux-gnu PYTHONPATH=$ROOT/usr/lib/python3/dist-packages
fi
[ $# -gt 0 ] || set -- bash zsh fish tcsh nu xonsh tmux
for it in "$@"; do
  name=${it%%=*} path=${it#*=}
  path=$(command -v "$path") || { echo "skip $name, which isn't installed"; continue; }
  mkdir "$temp/${#jobs[@]}"
  timeout ${LIMIT:-55} python3 tests/shell.py "$name" "$path" "$temp/${#jobs[@]}" > "$temp/${#jobs[@]}.log" 2>&1 & jobs+=($!)
done
for it in "${!jobs[@]}"; do wait "${jobs[$it]}" || failed=1; cat "$temp/$it.log"; done
exit $failed
