# Tells openTerm2 where prompts and commands start and end, what was typed, and which computer and folder the shell is in.
# openTerm2 loads this by itself. To use it in other shells, such as over SSH, put it into a folder of $nu.user-autoload-dirs.
# nushell marks prompts and commands itself, and this turns it on.

# For your own prompt: this is where the mark goes.
def iterm2_prompt_mark []: nothing -> string { "\u{1b}]133;A\u{7}" }

# For your own variables, which are sent before each prompt, put a closure into config.nu that gives a record with them:
# $env.iterm2_print_user_vars = {|| {gitBranch: (git branch --show-current)} }
def iterm2_set_user_var [name: string, value: any]: nothing -> nothing {
  print -n $"\u{1b}]1337;SetUserVar=($name)=($value | into string | encode base64)\u{7}"
}

# GNU screen would show the sequences, but tmux knows them.
def _ot_is_wanted []: nothing -> bool {
  let term = $env.TERM? | default ""
  let is_known = "TMUX" in $env or "ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX" in $env or $term == "screen-256color"
  $nu.is-interactive and $env._ot_ready? != $nu.pid and ($is_known or $term !~ '^($|dumb$|linux$|screen)')
}

if (_ot_is_wanted) {
  $env._ot_ready = $nu.pid
  $env.config.shell_integration.osc133 = true
  $env.config.shell_integration.osc7 = true
  let host = sys host | get hostname
  let user = if "USER" in $env { $env.USER } else { whoami }
  $env.config.hooks.pre_prompt = ($env.config.hooks.pre_prompt? | default [] | append {||
    let host = $env.iterm2_hostname? | default $host
    let folder = $env.PWD | str replace --all --regex '[[:cntrl:]]' ''
    print -n $"\u{1b}]1337;RemoteHost=($user)@($host)\u{7}\u{1b}]1337;CurrentDir=($folder)\u{7}"
    if "iterm2_print_user_vars" in $env {
      let own = try { do $env.iterm2_print_user_vars } catch { {} }
      if ($own | describe) starts-with "record" { $own | items {|name, value| iterm2_set_user_var $name $value } | ignore }
    }
  })
  $env.config.hooks.pre_execution = ($env.config.hooks.pre_execution? | default [] | append {||
    let text = commandline
    if ($text | str trim | is-not-empty) { print -n $"\u{1b}]1337;CommandLine=($text | encode base64)\u{7}" }
  })
  print -n "\u{1b}]1337;ShellIntegrationVersion=1;nu\u{7}"
}
