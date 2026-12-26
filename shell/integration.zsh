# Tells openTerm2 where prompts and commands start and end, what was typed, and which computer and folder the shell is in.
# openTerm2 loads this by itself. To use it in other shells, such as over SSH, source it from .zshrc.
[[ -o interactive && -z ${_ot_ready-} && -z ${ITERM_SHELL_INTEGRATION_INSTALLED-} ]] || return 0
# GNU screen would show the sequences, but tmux knows them.
if [[ -z ${ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX-} && -z ${TMUX-} ]]; then
  case ${TERM-} in (screen-256color) ;; (''|dumb|linux|screen*) return 0 ;; esac
fi
# Your aliases must not get into the functions below.
[[ -o aliases ]] && _ot_aliases=1 && setopt no_aliases
typeset -g _ot_ready=1 _ot_last=0 _ot_ran= _ot_user=${USER:-${(%):-%n}}

# For your own prompt: %{$(iterm2_prompt_mark)%} is where the mark goes.
iterm2_prompt_mark() { printf '\e]133;A\a' }

# For your own iterm2_print_user_vars, which runs before each prompt: iterm2_set_user_var NAME VALUE
iterm2_set_user_var() { printf '\e]1337;SetUserVar=%s=%s\a' "$1" "$(_ot_base64 "${2-}")" }

_ot_base64() { emulate -L zsh; local it; it=$(print -rn -- "$1" | command base64 2> /dev/null); print -rn -- "${it//$'\n'/}" }

# Puts a mark before a prompt and one after it, unless it has them: _ot_wrap VARIABLE KIND
_ot_wrap() {
  [[ -z ${(P)1-} || ${(P)1} == *'133;B'* ]] || typeset -g "$1"=$'%{\e]133;P;k='"$2"$'\a%}'"${(P)1}"$'%{\e]133;B\a%}'
}

_ot_status() { _ot_last=$? }

_ot_precmd() {
  local has_percent=0; [[ -o prompt_percent ]] && has_percent=1
  emulate -L zsh
  # iTerm2's own script does the same as this one, and .zshrc may have loaded it by now.
  if [[ -n ${ITERM_SHELL_INTEGRATION_INSTALLED-} ]]; then
    precmd_functions=(${precmd_functions:#_ot_*}) preexec_functions=(${preexec_functions:#_ot_*})
    return
  fi
  [[ $_ot_ready == 1 ]] && printf '\e]1337;ShellIntegrationVersion=1;zsh\a' && _ot_ready=2
  # The first prompt has no command before it, and neither does the one after an empty line.
  [[ -n $_ot_ran ]] && printf '\e]133;D;%s\a' "$_ot_last"
  _ot_ran=
  local host=${iterm2_hostname-$HOST} folder=$PWD
  if [[ $folder == *[^A-Za-z0-9/._~+,@-]* ]]; then
    # A name can have anything in it, also sequences.
    local letter; local -a letters; setopt local_options no_multibyte extended_glob
    folder=${folder//(#m)[^A-Za-z0-9\/._~+,@-]/%${(l:2::0:)$(([##16] #MATCH))}}
  fi
  printf '\e]1337;RemoteHost=%s@%s\a\e]1337;CurrentDir=%s\a\e]7;file://%s%s\a' \
    "$_ot_user" "$host" "${PWD//[[:cntrl:]]/}" "$host" "$folder"
  (( $+functions[iterm2_print_user_vars] )) && iterm2_print_user_vars
  if (( $+functions[p10k] )) && [[ -z ${ITERM2_SQUELCH_MARK-} ]]; then
    # powerlevel10k writes the prompt after this has run, and has marks of its own. The other sequences it would send again.
    typeset -g POWERLEVEL9K_TERM_SHELL_INTEGRATION=true
    unset _p9k__iterm_cmd
  elif ((has_percent)); then
    # Themes write the prompt again each time, so this has to come after them.
    if [[ ${PS1-} != *'133;B'* ]]; then
      [[ -n ${ITERM2_SQUELCH_MARK-} || ${PS1-} == *iterm2_prompt_mark* || ${PS1-} == *'133;A'* ]] || PS1=$'%{\e]133;A\a%}'${PS1-}
      PS1+=$'%{\e]133;B\a%}'
    fi
    _ot_wrap PS2 s
    [[ -n ${ITERM2_SQUELCH_RPROMPT_MARK-} ]] || { for it in RPROMPT RPS1 RPROMPT2 RPS2; do _ot_wrap $it r; done }
  fi
  # Another function after this one may still write the prompt again. So the mark goes out now, and this is the last from then on.
  [[ ${precmd_functions[-1]} == _ot_precmd || -n ${ITERM2_SQUELCH_MARK-} ]] || iterm2_prompt_mark
  _ot_hook
}

# The first has to see the status, and the last the prompt that others have made.
_ot_hook() {
  emulate -L zsh
  [[ ${precmd_functions[1]} == _ot_status && ${precmd_functions[-1]} == _ot_precmd ]] ||
    precmd_functions=(_ot_status ${precmd_functions:#_ot_(status|precmd)} _ot_precmd)
}

_ot_preexec() {
  _ot_ran=1
  _ot_hook
  # Without a history, only the third has it.
  local text=$(_ot_base64 "${1:-${3-}}")
  [[ -n $text ]] && printf '\e]1337;CommandLine=%s\a' "$text"
  printf '\e]133;C\a'
}

typeset -ag precmd_functions preexec_functions
precmd_functions=(_ot_status $precmd_functions _ot_precmd)
preexec_functions+=(_ot_preexec)
[[ -n ${_ot_aliases-} ]] && setopt aliases
unset _ot_aliases
