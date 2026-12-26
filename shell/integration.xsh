# Tells openTerm2 where prompts and commands start and end, what was typed, and which computer and folder the shell is in.
# openTerm2 loads this by itself. To use it in other shells, such as over SSH, put it into ~/.config/xonsh/rc.d.
def _ot_load():
    import base64, getpass, shutil, socket, urllib.parse
    env, own = __xonsh__.env, __xonsh__.ctx
    term = env.get('TERM', '')
    # GNU screen would show the sequences, but tmux knows them.
    is_known = any(it in env for it in ('TMUX', 'ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX')) or term == 'screen-256color'
    if not env.get('XONSH_INTERACTIVE') or '_ot_ready' in own or not is_known and (term in ('', 'dumb', 'linux') or term.startswith('screen')):
        return
    own['_ot_ready'] = True
    state = {'ran': False}
    clean = lambda text: ''.join(it for it in str(text) if it.isprintable())
    encode = lambda text: base64.b64encode(str(text).encode(errors='surrogateescape')).decode()
    send = lambda *texts: print(*(f'\033]{it}\a' for it in texts), sep='', end='', flush=True)

    # For your own iterm2_print_user_vars, a function that runs before each prompt: iterm2_set_user_var(NAME, VALUE)
    own['iterm2_set_user_var'] = lambda name, value: send(f'1337;SetUserVar={name}={encode(value)}')
    # For your own prompt: $PROMPT = '{iterm2_prompt_start}' + $PROMPT + '{iterm2_prompt_end}'
    fields = env['PROMPT_FIELDS']
    for name, mark in (('prompt_start', 'A'), ('prompt_end', 'B'), ('right_prompt_start', 'P;k=r')):
        fields[f'iterm2_{name}'] = f'\001\033]133;{mark}\a\002'

    def mark(text, start):
        # A mark in a line without any text would get lost.
        rest = text.lstrip('\n')
        return '\n' * (len(text) - len(rest)) + '{iterm2_%s}%s{iterm2_prompt_end}' % (start, rest) if rest else text

    def wrap(name, start):
        text = env.get(name)
        if callable(text):
            if not getattr(text, 'is_marked', False):
                env[name] = marked = lambda: mark(text(), start)
                marked.is_marked = True
        elif text and 'iterm2_prompt_end' not in text:
            env[name] = mark(text, start)

    # The first time after all of your files, and then before each prompt, since something may have written these again.
    @events.on_pre_cmdloop
    def _ot_mark(**_):
        wrap('PROMPT', 'prompt_start')
        if 'ITERM2_SQUELCH_RPROMPT_MARK' not in env:
            wrap('RIGHT_PROMPT', 'right_prompt_start')

    @events.on_pre_prompt
    def _ot_prompt(**_):
        host, folder = env.get('iterm2_hostname') or socket.gethostname(), env['PWD']
        send(f'1337;RemoteHost={getpass.getuser()}@{host}', f'1337;CurrentDir={clean(folder)}',
             f'7;file://{host}{urllib.parse.quote(folder, errors="surrogateescape")}')
        if callable(own.get('iterm2_print_user_vars')):
            own['iterm2_print_user_vars']()
        _ot_mark()

    @events.on_precommand
    def _ot_before(cmd, **_):
        if cmd.strip():
            state['ran'] = True
            send('1337;CommandLine=' + encode(cmd.removesuffix('\n')), '133;C')

    @events.on_postcommand
    def _ot_after(rtn, **_):
        if state['ran']:
            state['ran'] = False
            send(f'133;D;{rtn}')
            # If the output doesn't end with a newline, the spaces go on into the next line, and the prompt starts there.
            print('\033[7m%\033[m' + ' ' * (shutil.get_terminal_size().columns - 1) + '\r\033[K', end='', flush=True)

    env.setdefault('MULTILINE_PROMPT_PRE', '\001\033]133;P;k=s\a\002')
    env.setdefault('MULTILINE_PROMPT_POS', '\001\033]133;B\a\002')
    send('1337;ShellIntegrationVersion=1;xonsh')

_ot_load()
del _ot_load
