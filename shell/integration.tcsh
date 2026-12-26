# Tells openTerm2 where prompts and commands start and end, what was typed, and which computer and folder the shell is in.
# openTerm2 loads this by itself. To use it in other shells, such as over SSH, source it at the end of .tcshrc or .login.
set _ot_wanted = 0
if ($?prompt && $?tcsh && $?TERM && ! $?_ot_ready && ! $?ITERM_SHELL_INTEGRATION_INSTALLED) then
  # GNU screen would show the sequences, but tmux knows them.
  if ("$TERM" != dumb && "$TERM" != linux && "$TERM" !~ screen*) set _ot_wanted = 1
  if ("$TERM" == screen-256color || $?TMUX || $?ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX) set _ot_wanted = 1
endif

if ($_ot_wanted) then
  set _ot_ready
  set _ot_last = 0
  set _ot_line = ()
  set _ot_host = "$HOST"
  if ($?iterm2_hostname) then
    set _ot_host = "$iterm2_hostname"
  endif

  # The parts that need a real language, for sh. This one gets what was typed, word by word.
  set _ot_before = 'case "$*" in *[\![:space:]]*) printf "\033]1337;CommandLine=%s\007\033]133;C\007" "$(printf %s "$*" | base64 | tr -d "\n")" ;; esac'
  # This one gets the status, the user, the computer, the folder, and what was typed. As it isn't known where the output ended,
  # there is a mark, and spaces that go on into the next line if it didn't end with a newline.
  set _ot_after = 'last=$1 user=$2 host=$3 folder=$4; shift 4; case "$*" in *[\![:space:]]*) printf "\033]133;D;%s\007" "$last"; it=$(stty size 2> /dev/null); it=${it#* }; [ "${it:-0}" -gt 1 ] && printf "\033[7m%%\033[m%*s\r\033[K" "$((it - 1))" "" ;; esac; it=$folder; case $it in *[\!A-Za-z0-9/._~+,@-]*) it=$(printf %s "$it" | od -An -v -tx1 | tr -d " \n" | sed "s/../%&/g; s/%2f/\//g") ;; esac; printf "\033]1337;RemoteHost=%s@%s\007\033]1337;CurrentDir=%s\007\033]7;file://%s%s\007" "$user" "$host" "$(printf %s "$folder" | tr -d "[:cntrl:]")" "$host" "$it"'

  # For your own _iterm2_user_defined_vars, an alias that runs before each prompt. The value has to be in base64:
  # alias _iterm2_user_defined_vars 'iterm2_set_user_var NAME `echo VALUE | base64`'
  alias iterm2_set_user_var 'printf "\033]1337;SetUserVar=%s=%s\007" \!:1 \!:2'
  if ("`alias _iterm2_user_defined_vars`" == "") alias _iterm2_user_defined_vars ':'

  # Your own aliases still run, and see the status. Lines of the files that tcsh reads at its start aren't commands of yours.
  set _ot_typed = 0
  set _ot_own = "`alias precmd`"
  alias _ot_precmd '/bin/sh -c "$_ot_after:q" openterm2 "$_ot_last" "$user:q" "$_ot_host:q" "$cwd:q" $_ot_line:q; set _ot_line = (); set _ot_typed = 1; _iterm2_user_defined_vars'
  if ("$_ot_own:q" == "") then
    alias precmd 'set _ot_last = $status; _ot_precmd'
  else
    alias _ot_own_precmd "$_ot_own:q"
    alias precmd 'set _ot_last = $status; /bin/sh -c "exit $_ot_last"; _ot_own_precmd; _ot_precmd'
  endif
  set _ot_own = "`alias postcmd`"
  if ("$_ot_own:q" == "") set _ot_own = ':'
  alias _ot_own_postcmd "$_ot_own:q"
  alias postcmd '_ot_own_postcmd; if ($_ot_typed) set _ot_line = (\!#:q); if ($_ot_typed) /bin/sh -c "$_ot_before:q" openterm2 \!#:q'

  # A prompt has to end with something that shows, or its last sequence gets lost. So the mark goes before the last space.
  setenv _ot_mark 'printf "%%{\033]133;%s\007%%}%s%%{\033]133;B\007%%} " "$_ot_kind" "${_ot_text% }"'
  setenv _ot_kind A
  setenv _ot_text "$prompt:q"
  set prompt = "`printenv _ot_mark | /bin/sh`"
  if ($?prompt2) then
    setenv _ot_kind 'P;k=s'
    setenv _ot_text "$prompt2:q"
    set prompt2 = "`printenv _ot_mark | /bin/sh`"
  endif
  if ($?rprompt && ! $?ITERM2_SQUELCH_RPROMPT_MARK) then
    setenv _ot_kind 'P;k=r'
    setenv _ot_text "$rprompt:q"
    set rprompt = "`printenv _ot_mark | /bin/sh`"
  endif
  unsetenv _ot_mark _ot_kind _ot_text
  unset _ot_own
  printf '\033]1337;ShellIntegrationVersion=1;tcsh\007'
endif
unset _ot_wanted
