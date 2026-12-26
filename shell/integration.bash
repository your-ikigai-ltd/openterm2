# Tells openTerm2 where prompts and commands start and end, what was typed, and which computer and folder the shell is in.
# openTerm2 starts bash with this file, so it reads yours first. In other shells, such as over SSH, source it at the end of .bashrc.
if [ -n "${OPENTERM2_BASH-}" ]; then
  _ot_start=$OPENTERM2_BASH; unset OPENTERM2_BASH
  if [ "$_ot_start" = login ]; then
    # A login shell reads /etc/profile and the first of these.
    [ -r /etc/profile ] && . /etc/profile
    for _ot_start in ~/.bash_profile ~/.bash_login ~/.profile; do [ -r "$_ot_start" ] && break; done
    [ -r "$_ot_start" ] && . "$_ot_start"
  else
    [ -r /etc/bash.bashrc ] && . /etc/bash.bashrc
    [ -r ~/.bashrc ] && . ~/.bashrc
  fi
  unset _ot_start
fi

# GNU screen would show the sequences, but tmux knows them. iTerm2's own script does the same as this one.
_ot_is_wanted() {
  [[ $- == *i* && -z ${_ot_ready-} && -z ${ITERM_SHELL_INTEGRATION_INSTALLED-} ]] || return 1
  [[ -n ${ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX-} || -n ${TMUX-} ]] && return 0
  case ${TERM-} in screen-256color) ;; ''|dumb|linux|screen*) return 1 ;; esac
}

if _ot_is_wanted; then
  _ot_ready=1 _ot_last=0 _ot_ran= _ot_none= _ot_before= _ot_aliases=
  _ot_version=$((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1]))
  _ot_host=${iterm2_hostname-$HOSTNAME} _ot_user=${USER:-$(command id -un)}
  # Your aliases must not get into the functions below.
  shopt -q expand_aliases && _ot_aliases=1 && shopt -u expand_aliases
fi

if [ -n "${_ot_version-}" ]; then
  # For your own prompt: \[$(iterm2_prompt_mark)\] is where the mark goes.
  iterm2_prompt_mark() { printf '\e]133;A\a'; }

  # For your own iterm2_print_user_vars, which runs before each prompt: iterm2_set_user_var NAME VALUE
  iterm2_set_user_var() { printf '\e]1337;SetUserVar=%s=%s\a' "$1" "$(builtin printf %s "${2-}" | command base64 | command tr -d '\n')"; }

  # What was typed. A line that isn't new in the history, such as one that starts with a space, is only on the screen.
  _ot_newest() { HISTTIMEFORMAT= builtin history 1 2>/dev/null; }
  _ot_command() {
    local LC_ALL=C text
    text=$(_ot_newest)
    [ "$text" != "$_ot_before" ] && shopt -q cmdhist || return 0
    text=${text#"${text%%[0-9]*}"}; text=${text#"${text%%[!0-9]*}"}
    text=$(builtin printf %s "${text#[ *] }" | command base64 2>/dev/null)
    [ -n "$text" ] && printf '\e]1337;CommandLine=%s\a' "${text//$'\n'/}"
  }

  # The folder as a part of an address, in _ot_folder. A name can have anything in it, also sequences.
  _ot_escape() {
    local LC_ALL=C text=$PWD letter at
    _ot_folder=$text
    case $text in *[!A-Za-z0-9/._~+,@-]*) ;; *) return 0 ;; esac
    _ot_folder=
    for ((at = 0; at < ${#text}; at++)); do
      letter=${text:at:1}
      case $letter in [A-Za-z0-9/._~+,@-]) ;; *) printf -v letter %02x "'$letter"; letter=%${letter:${#letter}-2} ;; esac
      _ot_folder+=$letter
    done
  }

  # The first has to see the status, and the last the prompt that others have made. They may have come after this file.
  _ot_hook() {
    local it= others
    if ((_ot_version >= 501)); then
      others=()
      for it in ${PROMPT_COMMAND[@]+"${PROMPT_COMMAND[@]}"}; do [[ $it == _ot_precmd ]] || others+=("$it"); done
      [[ $it == _ot_precmd ]] || PROMPT_COMMAND=(${others[@]+"${others[@]}"} _ot_precmd)
    else
      it=${PROMPT_COMMAND-}
      [[ $it == _ot_status$'\n'* && $it == *$'\n'_ot_precmd ]] && return
      it=${it#_ot_status$'\n'}; it=${it%$'\n'_ot_precmd}
      PROMPT_COMMAND=_ot_status$'\n'$it$'\n'_ot_precmd
    fi
  }
  # What others run before the prompt is no command of yours.
  _ot_status() { _ot_last=$? _ot_waits=; return $_ot_last; }

  _ot_precmd() {
    local last=$?
    ((_ot_version < 501)) && last=$_ot_last
    _ot_hook
    # Another function called this one, and there may still be more to come.
    [ ${#FUNCNAME[@]} -gt 1 ] && return $last
    shopt -q promptvars || _ot_ran=1
    if [ -n "$_ot_ran" ]; then
      printf '\e]133;D;%s\a' "$last"
      # If the output doesn't end with a newline, the spaces go on into the next line, and the prompt starts there.
      [ "${COLUMNS:-0}" -gt 1 ] && printf '\e[7m%%\e[m%*s\r\e[K' $((COLUMNS - 1)) ''
    fi
    _ot_ran=
    _ot_escape
    printf '\e]1337;RemoteHost=%s@%s\a\e]1337;CurrentDir=%s\a\e]7;file://%s%s\a' \
      "$_ot_user" "$_ot_host" "${PWD//[[:cntrl:]]/}" "$_ot_host" "$_ot_folder"
    declare -F iterm2_print_user_vars > /dev/null && iterm2_print_user_vars
    # Themes write the prompt again each time.
    if [[ ${PS1-} != *'133;B'* ]]; then
      [[ -n ${ITERM2_SQUELCH_MARK-} || ${PS1-} == *iterm2_prompt_mark* || ${PS1-} == *'133;A'* ]] || PS1='\[\e]133;A\a\]'${PS1-}
      PS1+='\[\e]133;B\a\]'
    fi
    [[ ${PS2-} == *'133;'* ]] || PS2='\[\e]133;P;k=s\a\]'${PS2-}'\[\e]133;B\a\]'
    _ot_before=$(_ot_newest)
    if ((_ot_version >= 404)); then
      if [[ ${PS0-} != *'133;C'* ]]; then
        # The sum sets a variable in this shell, and shows nothing.
        shopt -q promptvars && PS0=${PS0-}'${_ot_none:$((_ot_ran=1)):0}$(_ot_command)'
        PS0=${PS0-}'\e]133;C\a'
      fi
    else
      _ot_waits=1
    fi
    return $last
  }

  # Bash before 4.4 has no PS0, but a trap that runs before each command. Yours still runs after it.
  _ot_debug() {
    local last=$?
    [ -n "${_ot_waits-}" ] && [ -z "${COMP_LINE-}" ] || return $last
    case $BASH_COMMAND in _ot_*) return $last ;; esac
    _ot_waits= _ot_ran=1; _ot_command; printf '\e]133;C\a'
    return $last
  }
  if ((_ot_version < 404)); then
    _ot_trap() { _ot_own=${3-}; }
    eval "_ot_trap $(trap -p DEBUG)"
    trap "_ot_debug"$'\n'"$_ot_own" DEBUG
    unset -f _ot_trap; unset _ot_own
  fi

  _ot_hook
  printf '\e]1337;ShellIntegrationVersion=1;bash\a'
  [ -n "$_ot_aliases" ] && shopt -s expand_aliases
  unset _ot_aliases
fi
unset -f _ot_is_wanted
