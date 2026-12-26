# What Cascabel does for openTerm2 once it has cascabel.patch: SHELL_SO and HOST are a patched desktop.
source "$root/tests/lib.sh"
mkdir -p "$XDG_CONFIG_HOME/cascabel"; echo "terminal = $root/bin/openterm2" > "$XDG_CONFIG_HOME/cascabel/config"
say "key ff0d 64"                                # ⌘⏎
app=; for _ in $(seq 60); do app=$(pgrep -n -f "build/openterm2-cascabel"); [ -n "$app" ] && tr '\0' '\n' < /proc/$app/environ | grep -q "$OT_TEMP" && break; app=; sleep 0.1; done
check "⌘⏎ opens openTerm2" "$([ -n "$app" ] && echo yes)" yes
until_ok shells bash 1; sleep 0.7
say "key 64 64"; until_ok shells bash 2          # ⌘D
check "⌘D splits" "$(pgrep -P $app -x bash | wc -l)" 2
say "key 77 64"; until_ok shells bash 1          # ⌘W
check "⌘W closes a pane, and not the window" "$(pgrep -P $app -x bash | wc -l)" 1
type_in "sleep 2; echo awake > $OT_TEMP/z"; say "key 7a 64"   # ⌘Z
check_file "⌘Z doesn't stop what is running" "$OT_TEMP/z" awake
shot desktop; kill $app
