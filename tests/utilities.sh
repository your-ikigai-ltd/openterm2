#!/bin/bash
# Checks the utilities and the Python package against tests/fake_server.py: tests/utilities.sh [NAME...], where NAME is sequences,
# it2, terminal, ssh, tmux or python. Without one it is all of them. ROOT is a folder with unpacked packages, for tmux.
cd "$(dirname "$0")/.." || exit; root=$PWD; temp=$(mktemp -d); failed=0
trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$temp"' EXIT
export HOME=$temp/home XDG_RUNTIME_DIR=$temp/run TERM=xterm-256color LANG=C.UTF-8 PATH=$root/utilities:$PATH
mkdir -p "$HOME" "$XDG_RUNTIME_DIR"; cd "$HOME" || exit
unset TMUX TMUX_PANE STY OPENTERM2_SOCKET OPENTERM2_REMOTE TERM_SESSION_ID ITERM_SESSION_ID XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME ZDOTDIR SSH_TTY
if [ -n "${ROOT:-}" ]; then PATH=$PATH:$ROOT/usr/bin; export LD_LIBRARY_PATH=$ROOT/usr/lib/$(uname -m)-linux-gnu; fi
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: wanted '$3', got '$2'"; failed=1; fi; }
has() { case $2 in *"$3"*) echo "ok   $1" ;; *) echo "FAIL $1: no '$3' in '$2'"; failed=1 ;; esac; }
code() { "$@" > /dev/null 2>&1; echo $?; }
# Sequences in a form that can be read: ^[ is Esc and ^G is BEL.
seen() { "$@" 2>&1 | sed 's/\x1b/^[/g; s/\x07/^G/g'; }
b64() { printf %s "$1" | base64 | tr -d '\n'; }
server() { export OPENTERM2_SOCKET=$temp/$1.sock; python3 "$root/tests/fake_server.py" "$OPENTERM2_SOCKET" & for _ in $(seq 100); do [ -S "$OPENTERM2_SOCKET" ] && break; sleep 0.05; done; }
in_terminal() { python3 "$root/tests/fake_server.py" --terminal "$@"; }

sequences() {
  printf 'not really a picture' > "a b.png"
  check "imgcat" "$(seen imgcat "a b.png")" "^[]1337;File=name=$(b64 "a b.png");inline=1;size=20:$(b64 "not really a picture")^G"
  has "imgcat with a size" "$(seen imgcat -W 10 -H 50% -s "a b.png")" ";width=10;height=50%;preserveAspectRatio=0:"
  has "imgcat from a pipe" "$(seen imgcat -n x < "a b.png")" "name=$(b64 x);inline=1:"
  check "imgcat without the file" "$(code imgcat nothing)" 1
  has "imgls" "$(seen imgls "a b.png")" "width=4;height=2:$(b64 "not really a picture")^G"
  has "imgls has the name" "$(seen imgls)" "a b.png"
  has "it2cat" "$(seen it2cat -w -t text/markdown "a b.png")" ";inline=1;type=text/markdown;mode=wide:"
  has "it2dl" "$(seen it2dl "a b.png")" ";size=20;inline=0:"
  has "divider" "$(seen divider)" "File=inline=1;width=100%;height=1;preserveAspectRatio=0:iVBOR"
  check "it2attention" "$(seen it2attention start)$(seen it2attention fireworks)" "^[]1337;RequestAttention=yes^G^[]1337;RequestAttention=fireworks^G"
  check "it2copy" "$(echo "hé" | seen it2copy)" "^[]1337;Copy=:$(printf 'hé\n' | base64)^G"
  check "it2profile" "$(seen it2profile -s "My Profile")$(ITERM_PROFILE=x seen it2profile -r)" "^[]1337;SetProfile=My Profile^G^[]1337;SetProfile=x^G"
  check "it2setcolor" "$(seen it2setcolor fg fff br_red '#f0f0f0' tab default)" "^[]1337;SetColors=fg=fff^G^[]1337;SetColors=br_red=f0f0f0^G^[]1337;SetColors=tab=default^G"
  check "it2setcolor with a preset" "$(seen it2setcolor preset 'Light Background')" "^[]1337;SetColors=preset=Light Background^G"
  check "it2setcolor with a mistake" "$(it2setcolor fg fff bg nothing 2>/dev/null)$(code it2setcolor bg nothing)" 2
  check "it2setkeylabel" "$(seen it2setkeylabel set F1 Help)$(seen it2setkeylabel push .x)$(seen it2setkeylabel pop)" "^[]1337;SetKeyLabel=F1=Help^G^[]1337;PushKeyLabels=.x^G^[]1337;PopKeyLabels^G"
  check "it2universion" "$(seen it2universion set 9)$(seen it2universion push a)" "^[]1337;UnicodeVersion=9^G^[]1337;UnicodeVersion=push a^G"
  check "wrong words" "$(code it2universion set 7) $(code it2attention) $(code it2setkeylabel set F99 x)" "2 2 2"
  check "help" "$(for it in "$root"/utilities/*; do "$it" --help > /dev/null 2>&1 || echo "$it"; done)" ""
  # Another folder, since tmux isn't there or doesn't answer.
  has "tmux gets an envelope" "$(TERM=tmux-256color seen it2attention stop)" "^[Ptmux;^[^[]1337;RequestAttention=no^G^["
  has "and images in parts" "$(TERM=tmux-256color seen imgcat "a b.png")" "^[^[]1337;FilePart=$(b64 "not really a picture")^G"
  check "it2tip" "$(it2tip | head -c 20)$(for _ in $(seq 60); do it2tip; done | grep -c 'tip 5[0-9] of')$(it2tip)" "openTerm2 tip 1 of 52"
  has "it2tip -w" "$(it2tip -w)" "tip 1 of"
  # The state of a repository.
  mkdir repo; cd repo || return
  git init -q -b main .; git config user.name x; git config user.email x@example.com
  echo a > a; git add a; git commit -qm a
  has "it2git" "$(seen it2git)" "SetUserVar=gitBranch=$(b64 main)^G^[]1337;SetUserVar=gitDirty=$(b64 clean)^G"
  echo b >> a; echo c > new; echo d > "new 2"
  local text; text=$(seen it2git)
  has "it2git after a change" "$text" "gitDirty=$(b64 dirty)^G"
  has "it2git counts" "$text" "gitFilesChanged=$(b64 1)^G^[]1337;SetUserVar=gitFilesAdded=$(b64 2)^G"
  has "it2git counts lines" "$text" "gitLinesAdded=$(b64 1)^G^[]1337;SetUserVar=gitLinesDeleted=$(b64 0)^G"
  git stash -q; git checkout -q --detach
  has "it2git without a branch" "$(seen it2git)" "gitBranch=$(b64 "$(git rev-parse HEAD)")^G"
  cd ..; has "it2git elsewhere" "$(seen it2git)" "SetUserVar=gitBranch=^G"
}

it2_() {
  server it2; local first second third
  first=$(it2 session list --json | python3 -c 'import json,sys; print(json.load(sys.stdin)[0]["id"])')
  has "ls" "$(it2 ls)" "$first"
  second=$(it2 vsplit); third=$(it2 split -s "w0t0p0:$first")
  check "split" "$(it2 ls --json | grep -c '"id"')" 3
  it2 run -s "$first" "echo hello"; it2 send -s "$first" "half"
  check "run, send and read" "$(it2 session read -s "$first")" "$(printf '$ echo hello\nhello\n$ half')"
  check "read some lines" "$(it2 session read -s "$first" -n 2)" "$(printf 'hello\n$ half')"
  it2 run -a "echo all"; has "to all" "$(it2 session read -s "$second")" "echo all"
  it2 session capture -s "$first" -o shot --history > /dev/null; has "capture" "$(cat shot)" "hello"
  TERM_SESSION_ID=w0t0p0:$first it2 session set-var user.foo "a b"
  check "variables of the own session" "$(TERM_SESSION_ID=w0t0p0:$first it2 session get-var user.foo)-$(it2 session get-var user.foo -s "$second")" "a b-"
  check "a session that is gone" "$(TERM_SESSION_ID=w0t0p0:GONE it2 session get-var id)" "$third"
  check "in tmux" "$(TMUX=/x,1,0 TMUX_PANE=%5 it2 session get-var id)" "$third"
  check "no such pane" "$(code it2 session get-status --tmux /x,1,0 --tmux-pane %9) $(code it2 session get-status --tmux /x,1,0 --tmux-pane %9 --quiet-if-unresolved) $(code it2 session get-status --tmux x --tmux-pane %9)" "3 0 4"
  check "nothing given is as if it weren't there" "$(it2 session get-var id --session '' --tmux '' --tmux-pane '')" "$third"
  it2 session focus "$first"; check "focus" "$(it2 session get-var id)" "$first"
  check "format" "$(it2 session list --format '\(session.id)-\(session.nothing)' | head -1)" "$first-"
  it2 session set-name -s "$first" "new name"; has "set-name" "$(it2 ls)" "new name"
  it2 session set-color '#f80' -s "$first"; has "set-color" "$(it2 call session.get_property "{\"session\":\"$first\",\"names\":[\"Tab Color\"]}")" "#ff8800"
  it2 set-status --status working --dot-color '#ff9500' --background-tasks 2 > /dev/null
  it2 set-status --background-tasks-delta -5 > /dev/null
  check "tasks never go below nothing" "$(it2 session get-background-tasks)" 0
  check "only if" "$(it2 set-status --status done --if-turn-open true) $(it2 session get-status | grep '"status"')" 'nothing has changed   "status": "working",'
  it2 set-status --status '' > /dev/null; has "an empty value clears" "$(it2 session get-status)" '"status": null'
  check "options that don't go together" "$(code it2 set-status --background-tasks 1 --background-tasks-delta 1) $(code it2 set-status) $(code it2 set-status --then-status x)" "4 4 4"
  local clip; clip=$(it2 session add-clipping comment "a title" "some detail"); check "clippings" "$(code it2 session delete-clipping "$clip") $(code it2 session delete-clipping "$clip")" "0 3"
  it2 newtab > /dev/null; it2 tab goto 1; check "goto" "$(it2 session get-var id)" "$first"
  it2 tab next; it2 tab prev; it2 tab prev; it2 tab select 1; check "next, prev and select" "$(it2 session get-var id)" "$first"
  check "a tab that isn't there" "$(code it2 tab goto 9)" 3
  it2 new > /dev/null; it2 window resize 500 400; has "window" "$(it2 window list)" "500x400"
  it2 window fullscreen on; has "fullscreen" "$(it2 window list --json)" '"fullscreen": true'
  it2 window arrange save home; check "arrangements" "$(it2 window arrange list) $(code it2 window arrange restore home) $(code it2 window arrange restore other)" "home 0 3"
  it2 profile set Default font-size 18; it2 profile set Default bg-color '#123'; it2 profile set Default transparency 0.5
  local shown; shown=$(it2 profile show Default); has "profile" "$shown" "Monospace 18"; has "its colour" "$shown" "#112233"; has "a number" "$shown" "0.5"
  it2 profile apply Second -s "$first"; check "apply" "$(it2 session get-var profileName -s "$first")" "Second"
  it2 app theme light; check "app" "$(it2 app theme) $(it2 app version)" "light openTerm2 0.1.0"
  it2 app broadcast add "$first" "$second"; it2 run -s "$first" "echo both"; has "broadcast" "$(it2 session read -s "$second")" "echo both"
  it2 app broadcast off; check "broadcast off" "$(it2 app broadcast list)" ""
  check "invoke" "$(it2 app invoke 'iterm2.count(array: [1, "a, b", path])')" 3
  check "menu" "$(it2 app menu | head -1) $(code it2 app menu 'new tab') $(code it2 app menu nothing)" "Shell/New Tab 0 3"
  it2 app set copy_on_select true; check "settings" "$(it2 app get copy_on_select)" true
  has "notify" "$(it2 notify a b; it2 call fake.log)" "app.notify"
  has "auth" "$(it2 auth)" "connected to openTerm2"
  check "exit status" "$(code it2 nothing) $(code it2 session focus x) $(OPENTERM2_SOCKET=/x code it2 ls)" "4 3 2"
  has "help" "$(it2 --help)$(it2 help session set-status)" "--background-tasks-delta"

  # What Claude Code tells its hooks.
  hook() { printf '%s' "$1" | TERM_SESSION_ID=x:$first it2 handle-agent-hook; TERM_SESSION_ID=x:$first it2 session get-status | python3 -c 'import json,sys; it=json.load(sys.stdin); print(it["status"], it["detail"], it["turn_open"])'; }
  check "hook: a prompt" "$(hook '{"hook_event_name":"UserPromptSubmit"}')" "working None True"
  check "hook: a question" "$(hook '{"hook_event_name":"Notification","notification_type":"permission_prompt","message":"May I?"}')" "waiting May I? True"
  check "hook: the end" "$(hook '{"hook_event_name":"Stop","last_assistant_message":"All\ndone"}')" "done All done False"
  check "hook: nonsense" "$(hook 'x')$(echo x | code it2 handle-agent-hook)" "done All done False0"

  # Watching.
  timeout 2 it2 monitor output -f -s "$first" -p '^h' > output & timeout 2 it2 monitor variable user.x -s "$first" > variable &
  timeout 2 it2 monitor prompt -s "$first" > prompt & timeout 2 it2 monitor keystroke -s "$first" > keys &
  sleep 0.8; it2 run -s "$first" "echo hey"; it2 run -s "$first" "echo you"; it2 session set-var x 7 -s "$first"
  it2 call fake.event "{\"event\":\"keystroke\",\"params\":{\"session\":\"$first\",\"kind\":\"down\",\"characters\":\"A\",\"plain\":\"A\",\"keycode\":0,\"modifiers\":[\"shift\"]}}" > /dev/null
  sleep 0.6; check "monitor output" "$(cat output)" "hey"; check "monitor variable" "$(cat variable)" 7; check "monitor keystroke" "$(cat keys)" "shift+A"
  check "monitor prompt" "$(head -3 prompt)" "$(printf 'command echo hey\nended with 0\nprompt in /')"

  # The config file.
  cat > .it2rc.yaml <<'END'
# Two kinds of things.
profiles:
  dev:
    - command: echo first
    - split: vertical
    - pane2: "echo second: \"x\""
  servers:
    - split: 2x2
    - pane4: echo fourth  # the last one
aliases:
  hi: session run "echo hi there" --all
END
  it2 new > /dev/null; it2 load dev; has "load" "$(it2 session read)" "first"; has "its pane" "$(for it in $(it2 session list --format '\(session.id)'); do it2 session read -s "$it"; done)" 'second: "x"'
  it2 new > /dev/null; it2 load servers; check "load a square" "$(it2 call tab.list | python3 -c 'import json,sys; t=json.load(sys.stdin)["result" if False else "tabs"][-1]["root"]; print(t["vertical"], [len(it["children"]) for it in t["children"]])')" "True [2, 2]"
  it2 alias hi; has "alias" "$(it2 session read)" "hi there"
  check "config" "$(it2 config-path) $(it2 config-reload | cut -d' ' -f2-7) $(code it2 alias other)" "$HOME/.it2rc.yaml has 2 profiles and 1 aliases. 3"
  it2 session close -s "$second"; it2 window close; it2 session restart; it2 session clear; it2 app activate
  check "none of it was unknown" "$(it2 call fake.log | grep -c '"fake')" 0
}

# Through the terminal, as over SSH.
terminal() {
  unset OPENTERM2_SOCKET; export OPENTERM2_REMOTE=1
  printf 'uploaded' > up; tar -czf up.tgz up; rm up
  has "it2 through the terminal" "$(in_terminal it2 ls)" "Default"
  has "its own session" "$(in_terminal sh -c 'it2 session set-var foo bar; echo "[$(it2 session get-var user.foo)]"')" "[bar]"
  has "mistakes" "$(in_terminal sh -c 'it2 session focus x; echo "[$?]"')" "[3]"
  has "events" "$(LIMIT=3 EMIT='{"scope":"session","name":"user.x","value":"5"}' in_terminal sh -c 'timeout --foreground 1 it2 monitor variable user.x > got; echo "[$(cat got)]"')" "[5]"
  has "the terminal is as before" "$(in_terminal sh -c 'a=$(stty -g); it2 ls > /dev/null; it2getvar id > /dev/null; it2check; [ "$a" = "$(stty -g)" ] && echo "[same]"')" "[same]"
  has "it2getvar" "$(in_terminal sh -c 'echo "[$(it2getvar profileName)]"')" "[Default]"
  has "it2profile -g" "$(in_terminal sh -c 'echo "[$(it2profile -g)]"')" "[Default]"
  has "it2check" "$(in_terminal sh -c 'it2check && echo "[yes]"')" "[yes]"
  has "it2check elsewhere" "$(DEAF=1 in_terminal sh -c 'it2check || echo "[no]"')" "[no]"
  has "it2ul" "$(UPLOAD=$HOME/up.tgz in_terminal sh -c 'mkdir -p to; it2ul to; echo "[$(cat to/up)]"')" "[uploaded]"
  has "it2ul with nothing" "$(in_terminal sh -c 'it2ul; echo "[$?]"')" "[1]"
  check "without a terminal" "$(setsid sh -c 'it2 ls 2>/dev/null; echo $?; it2getvar x 2>/dev/null; echo $?; it2check; echo $?' | tr '\n' ' ')" "2 1 1 "
  unset OPENTERM2_REMOTE
}

# it2ssh with an ssh that runs the command here, in another home folder and with each shell.
ssh_() {
  mkdir -p bin far; cat > bin/ssh <<'END'
#!/bin/bash
# As ssh does: options, the host, and the rest is a line for the shell of the user there.
if [ "$1" = -G ]; then exit; fi
printf '%s\n' "$@" > "$HOME/arguments"
while [ $# -gt 0 ]; do case $1 in -p|-o|-l) shift 2 ;; -*) shift ;; *) break ;; esac; done
shift
cd "$FAR" && exec env -i HOME="$FAR" SHELL="$FAR_SHELL" TERM="$TERM" PATH="$FAR_PATH" LD_LIBRARY_PATH="${LD_LIBRARY_PATH-}" "$FAR_SHELL" -c "$*"
END
  chmod +x bin/ssh; export FAR=$HOME/far FAR_PATH=/usr/bin:/bin PATH=$HOME/bin:$PATH FAR_SHELL shell text
  for shell in bash zsh dash fish tcsh; do
    FAR_SHELL=$(command -v $shell) || continue
    text=$(it2ssh -p 22 -l me host "echo \"[a  b \$OPENTERM2_REMOTE]\"; (command -v it2; command -v imgcat) | wc -l; exit 5" 2>&1); code=$?
    case $shell in
      fish|tcsh) has "it2ssh with a command, $shell" "$(it2ssh host 'echo $OPENTERM2_REMOTE; which it2; exit 5' 2>&1)$?" "1
$FAR/.cache/openterm2-ssh/utilities/it25" ;;
      *) check "it2ssh with a command, $shell" "$(echo $text) $code" "[a b 1] 2 5" ;;
    esac
    [ $shell = dash ] && continue
    text=$(LIMIT=2.5 in_terminal it2ssh -o X=y host 2>&1 | sed 's/\x1b/^[/g')
    has "it2ssh, $shell with its integration" "$text" "ShellIntegrationVersion=1;$shell"
  done
  export FAR_SHELL=/bin/sh
  it2ssh --no-shell-integration -p 22 host ls > /dev/null; check "without it" "$(tr '\n' ' ' < arguments)" "-p 22 host ls "
  it2ssh -N host > /dev/null 2>&1; check "options without a shell" "$(tr '\n' ' ' < arguments)" "-N host "
  it2ssh -p22 host -v echo x > /dev/null 2>&1; check "options after the host" "$(head -3 arguments | tr '\n' ' ')" "-p22 host -v "
}

# A real tmux takes the envelopes off, and hands on the answers.
tmux_() {
  command -v tmux > /dev/null || { echo "skip tmux, which isn't installed"; return; }
  export TMUX_TMPDIR=$temp/run; printf 'set -g allow-passthrough on\n' > .tmux.conf
  has "an image out of tmux" "$(LIMIT=4 in_terminal tmux new-session "printf x | imgcat; sleep 0.5" | sed 's/\x1b/^[/g')" "]1337;FilePart=$(b64 x)"
  has "an answer into tmux" "$(LIMIT=6 in_terminal tmux new-session 'it2getvar profileName > got; sleep 0.3'; cat got)" "Default"
  has "it2 in tmux" "$(LIMIT=8 OPENTERM2_REMOTE=1 in_terminal tmux new-session -e OPENTERM2_REMOTE=1 'it2 ls > got 2>&1; sleep 0.3'; cat got)" "Default"
}

python_() { server python; PYTHONPATH=$root/python timeout 50 python3 "$root/tests/package.py" || failed=1; }

[ $# -gt 0 ] || set -- sequences it2 terminal ssh tmux python
logs=()
for it in "$@"; do
  case $it in sequences|terminal) name=$it ;; *) name=${it}_ ;; esac
  ( mkdir -p "$temp/$it"; export HOME=$temp/$it; cd "$HOME" || exit; trap 'kill $(jobs -p) 2>/dev/null' EXIT; $name > "$temp/$it.log" 2>&1; exit $failed ) & logs+=("$it:$!")
done
for it in "${logs[@]}"; do wait "${it#*:}" || failed=1; cat "$temp/${it%:*}.log"; done
exit $failed
