# Tells openTerm2 where prompts and commands start and end, what was typed, and which computer and folder the shell is in.
# openTerm2 loads this by itself. To use it in other shells, such as over SSH, source it from config.fish. For fish 3.1 and later.
# GNU screen would show the sequences, but tmux knows them.
function _ot_is_wanted
    status is-interactive; and not set -q _ot_ready; and not set -q ITERM_SHELL_INTEGRATION_INSTALLED; or return 1
    set -q ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX; or set -q TMUX; and return 0
    test "$TERM" = screen-256color; and return 0
    not string match -qr '^($|dumb$|linux$|screen)' -- "$TERM"
end

if _ot_is_wanted
    set -g _ot_ready 1
    # fish 4 marks prompts and commands itself, and from 4.3 on also the ends of prompts.
    set -g _ot_adds_marks 1
    set -g _ot_adds_ends 1
    set -l number (string match -r '^(\d+)\.(\d+)' -- $version)
    status test-feature mark-prompt 2>/dev/null
    if test $status -ne 1 -a "$number[2]" -ge 4
        set _ot_adds_marks 0
        test "$number[2]" -gt 4 -o "$number[3]" -ge 3; and set _ot_adds_ends 0
    end

    # For your own prompt: this is where the mark goes.
    function iterm2_prompt_mark
        printf '\e]133;A\a'
    end

    # For your own iterm2_print_user_vars, which runs before each prompt: iterm2_set_user_var NAME VALUE
    function iterm2_set_user_var
        printf '\e]1337;SetUserVar=%s=%s\a' "$argv[1]" (printf %s "$argv[2]" | base64 | string join '')
    end

    # Puts marks around what a function prints: _ot_wrap FUNCTION START
    function _ot_wrap
        functions -q $argv[1]; or return
        string match -q '*_ot_own_*' -- (functions $argv[1]); and return
        functions -e _ot_own_$argv[1]
        functions -c $argv[1] _ot_own_$argv[1]
        # The status has to be what the command left, so nothing may run before the function.
        echo "function $argv[1]
            set -l text (_ot_own_$argv[1] | string collect -N)
            test -n \"\$text\"; and printf '$argv[2]%s\e]133;B\a' \"\$text\"
        end" | source
    end

    function _ot_prompt --on-event fish_prompt
        if set -q ITERM_SHELL_INTEGRATION_INSTALLED
            # iTerm2's own script does the same as this one, and config.fish has loaded it by now.
            functions -e _ot_prompt _ot_preexec _ot_postexec
            return
        end
        if test $_ot_ready = 1
            printf '\e]1337;ShellIntegrationVersion=1;fish\a'
            set _ot_ready 2
        end
        set -l host $hostname
        set -q iterm2_hostname; and set host $iterm2_hostname
        printf '\e]1337;RemoteHost=%s@%s\a\e]1337;CurrentDir=%s\a\e]7;file://%s%s\a' \
            "$USER" "$host" (string replace -ar '[[:cntrl:]]' '' -- "$PWD" | string join '') "$host" (string escape --style=url -- "$PWD")
        functions -q iterm2_print_user_vars; and iterm2_print_user_vars
        # Themes may have written these again.
        set -q ITERM2_SQUELCH_RPROMPT_MARK; or _ot_wrap fish_right_prompt '\e]133;P;k=r\a'
        test $_ot_adds_ends = 1; and _ot_wrap fish_prompt ''
        test $_ot_adds_marks = 1; and not set -q ITERM2_SQUELCH_MARK
        and not string match -q '*iterm2_prompt_mark*' -- (functions fish_prompt _ot_own_fish_prompt 2>/dev/null)
        and iterm2_prompt_mark
    end

    function _ot_preexec --on-event fish_preexec
        test -n "$argv[1]"; or return
        printf '\e]1337;CommandLine=%s\a' (printf %s "$argv[1]" | base64 | string join '')
        test $_ot_adds_marks = 1; and printf '\e]133;C\a'
    end

    function _ot_postexec --on-event fish_postexec
        set -l last $status
        test $_ot_adds_marks = 1 -a -n "$argv[1]"; and printf '\e]133;D;%s\a' $last
    end
end
functions -e _ot_is_wanted
