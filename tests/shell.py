"""Runs a shell in a terminal of its own, types lines, and checks the sequences: tests/shell.py NAME PATH FOLDER."""
import base64, fcntl, os, pty, re, select, shutil, struct, subprocess, sys, termios, time, urllib.parse

name, path, temp = sys.argv[1:]
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
data, home, failed = root + '/shell', temp + '/home', 0
WIDTH = 80
SEQUENCE = re.compile(rb'\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)|\x1bP[^\x1b]*\x1b\\|\x1b\[[0-9;:?<>=]*[ -/]*[@-~]|\x1b[()][0-9A-B]|\x1b[=>78cHMD]')


def check(what, got, wanted=True):
    global failed
    if got != wanted:
        failed = 1
    print(f'ok   {label}: {what}' if got == wanted else f'FAIL {label}: {what}: wanted {wanted!r}, got {got!r}')


# xonsh writes the end of a prompt only when something comes after it.
HAS_PROMPT = (lambda it: b'133;A' in it.rpartition(b'133;D')[2] and b'133;A' in it.rpartition(b'RemoteHost')[2]) if name == 'xonsh' else (lambda it: b'133;B' in it)


class Terminal:
    """A shell, and what it has written. `events` are the marks and texts: (name, value, column)."""

    def __init__(self, files={}, env={}, argv=None, usual=True):
        shutil.rmtree(home, ignore_errors=True)
        for it, text in files.items():
            os.makedirs(os.path.dirname(f'{home}/{it}'), exist_ok=True)
            with open(f'{home}/{it}', 'w') as file:
                file.write(text)
        os.makedirs(home + '/run', mode=0o700, exist_ok=True)
        keep = {it: os.environ[it] for it in ('PATH', 'LD_LIBRARY_PATH', 'PYTHONPATH', 'USER') if it in os.environ}
        keep |= {'HOME': home, 'TERM': 'xterm-256color', 'LANG': 'C.UTF-8', 'HISTFILE': home + '/history', 'XDG_RUNTIME_DIR': home + '/run'}
        keep |= {f'XDG_{it}_HOME': f'{home}/.{place}' for it, place in (('CONFIG', 'config'), ('DATA', 'data'), ('CACHE', 'cache'), ('STATE', 'state'))}
        starts, more = start(name, path) if usual else ([path], {})
        keep |= more | env
        self.pid, self.fd = pty.fork()
        if not self.pid:
            os.chdir(home)
            os.execvpe(path, argv or starts, {it: value for it, value in keep.items() if value is not None})
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, WIDTH, 0, 0))
        self.all = b''
        self.first = self.read()

    def read(self, until=None):
        """Everything until the shell waits for a line, which is after the last end of a prompt."""
        text, end, is_there = b'', time.time() + 8, until or HAS_PROMPT
        while time.time() < end:
            ready = select.select([self.fd], [], [], 0.15 if is_there(text) else 0.05)[0]
            if not ready:
                if is_there(text):
                    break
                continue
            try:
                more = os.read(self.fd, 65536)
            except OSError:
                break
            # Some shells ask what the terminal is, and wait for an answer.
            if b'\x1b[6n' in more:
                os.write(self.fd, b'\x1b[1;1R')
            if b'\x1b[c' in more or b'\x1b[0c' in more:
                os.write(self.fd, b'\x1b[?62;22c')
            text += more
        self.all += text
        self.events = list(events(text))
        return text

    def type(self, line, until=None, end='\r'):
        os.write(self.fd, (line + end).encode('utf8', 'surrogateescape'))
        return self.read(until)

    def close(self):
        try:
            os.kill(self.pid, 9)
        except OSError:
            pass
        os.close(self.fd)
        os.waitpid(self.pid, 0)

    def values(self, kind):
        return [it[1] for it in self.events if it[0] == kind]

    def kinds(self):
        return [it[0] for it in self.events if it[0] != 'text']

    def output(self):
        """What is between the start of the output and its end."""
        texts, is_output = [], False
        for kind, value, _ in self.events:
            if kind == 'C':
                texts, is_output = [], True
            elif kind == 'D':
                break
            elif kind == 'text' and is_output:
                texts.append(value)
        return ''.join(texts).replace('\r', '')


def start(name, path):
    """How openTerm2 starts each shell: its arguments, and what is different in its environment."""
    folders = os.environ.get('XDG_DATA_DIRS') or '/usr/local/share:/usr/share'
    if name == 'bash':
        return [path, '--rcfile', data + '/integration.bash'], {'OPENTERM2_BASH': '1'}
    if name == 'zsh':
        return [path], {'ZDOTDIR': data + '/zsh'}
    if name in ('fish', 'nu'):
        return [path], {'XDG_DATA_DIRS': f'{data}:{folders}', 'OPENTERM2_DATA_DIRS': folders}
    if name == 'tcsh':
        return [path], {'HOME': data + '/tcsh', 'OPENTERM2_HOME': home}
    if name == 'xonsh':
        return [path], {'XONSHRC_DIR': f'/etc/xonsh/rc.d:{home}/.config/xonsh/rc.d:{data}/xonsh', 'OPENTERM2_XONSHRC_DIR': ''}
    return [path], {}


def events(text):
    column, at = 0, 0
    def write(part):
        nonlocal column
        for letter in part.decode('utf8', 'replace'):
            if letter == '\r':
                column = 0
            elif letter == '\b':
                column = max(0, column - 1)
            elif letter >= ' ':
                # A letter in the last column leaves the cursor there, until the next one comes.
                column = 1 if column >= WIDTH else column + 1
    for match in SEQUENCE.finditer(text):
        if match.start() > at:
            write(text[at:match.start()])
            yield 'text', text[at:match.start()].decode('utf8', 'replace'), column
        at, found = match.end(), match[0]
        if found.startswith(b'\x1b]'):
            words = found[2:-1 if found.endswith(b'\x07') else -2].decode('utf8', 'surrogateescape')
            number, _, rest = words.partition(';')
            if number == '133':
                kind, _, more = rest.partition(';')
                part = re.search(r'k=(\w)', more)
                if kind in 'ANP' and part and part[1] != 'i':
                    kind = f'P{part[1]}'
                yield ('repaint' if kind == 'P' else kind), more, column
            elif number == '1337':
                kind, _, value = rest.partition('=')
                if kind == 'CommandLine':
                    value = base64.b64decode(value, validate=True).decode()
                elif kind == 'SetUserVar':
                    value, _, coded = value.partition('=')
                    value = value, base64.b64decode(coded, validate=True).decode().rstrip('\n')
                yield kind, value, column
            elif number == '7':
                yield 'url', urllib.parse.unquote(rest, errors='surrogateescape'), column
        elif move := re.fullmatch(rb'\x1b\[(\d*)([CDG])', found):
            size = int(move[1] or 1)
            column = min(WIDTH - 1, {b'C': column + size, b'D': max(0, min(column, WIDTH - 1) - size), b'G': size - 1}[move[2]])
    if text[at:]:
        write(text[at:])
        yield 'text', text[at:].decode('utf8', 'replace'), column


host = os.uname().nodename
user = subprocess.run(['id', '-un'], capture_output=True, text=True).stdout.strip()

# What each shell's own files set: a prompt, a right prompt, and a variable. Then the lines that are typed.
VARIABLE = {
    'bash': 'iterm2_print_user_vars() { iterm2_set_user_var foo "bar baz"; }\n',
    'fish': 'function iterm2_print_user_vars; iterm2_set_user_var foo "bar baz"; end\n',
    'tcsh': "alias _iterm2_user_defined_vars 'iterm2_set_user_var foo `echo bar baz | base64`'\n",
    'nu': '$env.iterm2_print_user_vars = {|| {foo: "bar baz"} }\n',
    'xonsh': "def iterm2_print_user_vars():\n    iterm2_set_user_var('foo', 'bar baz')\n",
}
VARIABLE['zsh'] = VARIABLE['bash']
FILES = {
    'bash': {'.bashrc': "PS1='left> '\n" + VARIABLE['bash']},
    'zsh': {'.zshrc': "PS1='left> ' RPROMPT='<right>'\n" + VARIABLE['zsh']},
    'fish': {'.config/fish/config.fish': "function fish_greeting; end\nfunction fish_prompt; echo -n 'left> '; end\n"
             "function fish_right_prompt; echo -n '<right>'; end\n" + VARIABLE['fish']},
    'tcsh': {'.tcshrc': "set prompt='left> ' rprompt='<right>' history=100\n" + VARIABLE['tcsh']},
    'nu': {'.config/nushell/config.nu': '$env.config.show_banner = false\n$env.PROMPT_COMMAND = "left"\n$env.PROMPT_INDICATOR = "> "\n'
           '$env.PROMPT_COMMAND_RIGHT = "<right>"\n' + VARIABLE['nu'], '.config/nushell/env.nu': ''},
    'xonsh': {'.xonshrc': "$PROMPT = 'left> '\n$RIGHT_PROMPT = '<right>'\n" + VARIABLE['xonsh']},
}
CHILD = '^' if name == 'nu' else ''
NO_NEWLINE = 'print -n abc' if name == 'nu' else 'printf abc'
MULTILINE = {'nu': ("['one", "two']"), 'xonsh': ("print('''one", "two''')"), 'tcsh': ("echo 'one\\", "two'")}.get(name, ("echo 'one", "two'"))
# nushell can't go to a folder with control letters.
ODD = 'x y é%41' if name == 'nu' else 'x\x07\x1b]0;y é%41'


def basics():
    shell = Terminal(FILES[name])
    label_ = f'{path}'
    check('says which shell it is', shell.values('ShellIntegrationVersion'), [f'1;{name}'])
    check('user and computer', shell.values('RemoteHost')[:1], [f'{user}@{host}'])
    check('folder', shell.values('CurrentDir')[:1], [home])
    check('address', shell.values('url')[-1:], [f'file://{host}{home}'])
    check('variable', shell.values('SetUserVar')[:1], [('foo', 'bar baz')])
    prompt = ''.join(it[1] for it in shell.events[max(at for at, it in enumerate(shell.events) if it[0] == 'A'):] if it[0] == 'text')
    check('prompt is between the marks', 'left> ' in prompt)

    shell.type('echo hello')
    check('what was typed', shell.values('CommandLine'), ['echo hello'])
    check('output', shell.output().split('\n')[0], 'hello')
    check('status', shell.values('D'), ['0'])
    kinds = [it for it in shell.kinds() if it in ('CommandLine', 'C', 'D', 'RemoteHost', 'A')]
    # xonsh draws the prompt once more when the line is done.
    order = kinds[min(kinds.index(it) for it in ('CommandLine', 'C')):]
    wanted = ['C', 'CommandLine'] if name == 'fish' and shell_marks_itself() else ['CommandLine', 'C']
    check('order', order[:5], wanted + ['D', 'RemoteHost', 'A'])

    shell.type(CHILD + 'false')
    check('a failed command', shell.values('D'), ['1'])
    shell.type(CHILD + 'false')
    check('the same again', shell.values('D'), ['1'])
    shell.type('')
    check('an empty line has no command', [it for it in shell.kinds() if it in ('CommandLine', 'D')], [])
    shell.type(NO_NEWLINE)
    check('output without a newline', shell.output().strip()[:3], 'abc')
    check('the prompt starts at the left', [it[2] for it in shell.events if it[0] == 'A'][:1], [0])

    # fish only takes the line away.
    shell.type('abc', end='\x03', until=(lambda it: b'abc' in it) if name == 'fish' else None)
    check('Ctrl+C is no command', [it for it in shell.kinds() if it in ('CommandLine', 'C')], [])
    if name == 'fish':
        shell.type('', end='\x15', until=lambda it: True)
    shell.type(MULTILINE[0], until=lambda it: b'one' in it)
    if name != 'fish':
        check('second prompt', 'Ps' in shell.kinds())
    shell.type(MULTILINE[1] + ('\r' if name == 'xonsh' else ''))
    check('two lines', shell.values('CommandLine'), ['\n'.join(MULTILINE)])
    check('their output', 'one' in shell.output() and 'two' in shell.output())

    os.mkdir(f'{home}/{ODD}')
    shell.type("cd ([$env.HOME, (ls -s $env.HOME | where name =~ '^x' | get 0.name)] | path join)" if name == 'nu' else
               "cd @(__import__('glob').glob($HOME + '/x*')[0])" if name == 'xonsh' else 'cd ~/x*')
    check('a folder with an odd name', shell.values('url')[-1:], [f'file://{host}{home}/{ODD}'])
    check('and without its control letters', shell.values('CurrentDir')[-1:], [f'{home}/' + ODD.replace('\x07', '').replace('\x1b', '')])
    if name != 'bash':
        right = [''.join(it[1] for it in shell.events[at:at + 1 + [it[0] for it in shell.events[at:]].index('B')] if it[0] == 'text')
                 for at, it in enumerate(shell.events) if it[0] == 'Pr']
        check('right prompt', bool(right) and '<right' in right[-1])
    shell.type('^env' if name == 'nu' else 'env')
    names = {'zsh': ['ZDOTDIR', 'OPENTERM2_ZDOTDIR'], 'tcsh': ['OPENTERM2_HOME'], 'xonsh': ['OPENTERM2_XONSHRC_DIR']}.get(name, ['OPENTERM2_BASH', 'OPENTERM2_DATA_DIRS'])
    lines = shell.output().split('\n')
    check('nothing is left in the environment', [it for it in lines if it.partition('=')[0] in names or data in it], [])
    check('your home folder', f'HOME={home}' in lines)
    shell.close()


def shell_marks_itself():
    version = subprocess.run([path, '--version'], capture_output=True, text=True, env=os.environ | {'HOME': temp}).stdout
    return bool(re.search(r'version [4-9]', version))


def limits():
    loaded = lambda text: b'ShellIntegrationVersion' in text
    quiet = lambda text: b'left' in text
    for env, wanted in (({'TERM': 'screen'}, False), ({'TERM': 'dumb'}, False), ({'TERM': 'screen', 'TMUX': '/x,1,0'}, True), ({'TERM': 'screen-256color'}, True),
                        ({'TERM': 'screen', 'ITERM_ENABLE_SHELL_INTEGRATION_WITH_TMUX': '1'}, True)):
        shell = Terminal(FILES[name], env)if wanted else None
        if not wanted:
            Terminal.read, keep = (lambda self, until=None: keep(self, until or quiet)), Terminal.read
            shell = Terminal(FILES[name], env)
            Terminal.read = keep
        check(' '.join(f'{it}={value}' for it, value in env.items()) + (' loads it' if wanted else ' does not'), loaded(shell.all), wanted)
        shell.close()


def prompts(files, env={}, delay=''):
    """A theme that writes its prompt again each time."""
    shell = Terminal(files, env)
    ends = []
    for line in ('echo hi', CHILD + 'false', ''):
        shell.type(line)
        is_marked = 'A' in shell.kinds() and 'B' in shell.kinds()[shell.kinds().index('A'):] or name == 'xonsh'
        ends.append((shell.values('CommandLine'), shell.values('D')[:1], is_marked))
    check('typed, ended and marked', ends, [(['echo hi'], ['0'], True), ([CHILD + 'false'], ['1'], True), ([], [], True)])
    shell.close()
    return shell


def bash():
    global label
    label = f'{path} with a strict .bashrc'
    shell = prompts({'.bashrc': '''set -u; HISTCONTROL=ignorespace HISTTIMEFORMAT='%F '
alias printf='echo no' local='echo no' history='echo no'
trap 'traps=$((${traps-0} + 1))' DEBUG
PS0='own-ps0 '; PROMPT_COMMAND='seen=$?; own=$((${own-0} + 1))'
PS1='$seen $? > '
'''})
    check('$? is what the command left', b'1 1 > ' in shell.all)
    if version() >= (4, 4):
        check('its PS0 stays', b'own-ps0 ' in shell.all)
    check('its PROMPT_COMMAND and trap', b'no' not in shell.first)
    shell = Terminal({'.bashrc': 'PROMPT_COMMAND="own=1"; PS1="> "'})
    shell.type(' echo secret')
    check('a line that the history has', shell.values('CommandLine'), [' echo secret'])
    shell.type('')
    check('an empty line is no command, whatever PROMPT_COMMAND runs', [it for it in shell.kinds() if it in 'CD'], [])
    shell.type('HISTCONTROL=ignoreboth')
    shell.type(' echo secret')
    check('a line that the history leaves out', (shell.values('CommandLine'), shell.values('D')), ([], ['0']))
    # Before 5.1 it isn't a list, so this takes ours away.
    if version() >= (5, 1):
        shell.type('trap "echo trapped" DEBUG; PROMPT_COMMAND="PS1=changed-"')
        shell.type('echo x')
        shell.type('echo y')
        check('after another PROMPT_COMMAND', (shell.values('CommandLine'), shell.values('D')), (['echo y'], ['0']))
    shell.close()
    label = f'{path} with ITERM2_SQUELCH_MARK'
    shell = Terminal({'.bashrc': 'ITERM2_SQUELCH_MARK=1; PS1="one\\n\\[\\$(iterm2_prompt_mark)\\]two"'})
    marked = [at for at, it in enumerate(shell.events) if it[0] == 'A']
    check('the mark is where the prompt has it', [shell.events[it + 1][1] for it in marked][:1], ['two'])
    shell.close()
    label = f'{path} as a login shell'
    shell = Terminal({'.profile': 'PS1="profile> "', '.bashrc': 'PS1="bashrc> "'}, {'OPENTERM2_BASH': 'login'})
    check('reads .profile', b'profile> ' in shell.all)
    shell.close()


def version():
    return tuple(int(it) for it in re.search(r'(\d+)\.(\d+)', subprocess.run([path, '--version'], capture_output=True, text=True).stdout).groups())


def zsh():
    global label
    label = f'{path} with a theme'
    # The theme comes after openTerm2's file, and writes the prompt before each line.
    prompts({'.zshrc': '''setopt nounset ksh_arrays sh_word_split
theme() { local last=$?; PROMPT="$last %~ > "; RPROMPT="<right>"; precmd_functions=(${precmd_functions[@]:#theme} theme) }
precmd_functions+=(theme)
alias printf='echo no' local='echo no'
'''})
    label = f'{path} with ITERM2_SQUELCH_MARK'
    shell = Terminal({'.zshrc': 'ITERM2_SQUELCH_MARK=1 ITERM2_SQUELCH_RPROMPT_MARK=1; setopt prompt_subst; RPROMPT=r; PS1=$\'one\\n%{$(iterm2_prompt_mark)%}two\''})
    marked = [at for at, it in enumerate(shell.events) if it[0] == 'A']
    check('the mark is where the prompt has it', [shell.events[it + 1][1] for it in marked][:1], ['two'])
    check('no mark at the right', 'Pr' in shell.kinds(), False)
    shell.close()
    label = f'{path} with ZDOTDIR'
    shell = Terminal({'z/.zshrc': 'PS1="own> "'}, {'OPENTERM2_ZDOTDIR': home + '/z'})
    check('reads the files there', b'own> ' in shell.all)
    shell.close()


def tcsh():
    global label
    label = f'{path} with its own aliases'
    shell = prompts({'.tcshrc': """set prompt='> '; alias precmd 'echo -n "(pre $status)"'; alias postcmd 'echo -n "(post)"'\n"""})
    check('they still run, and see the status', b'(pre 1)' in shell.all and b'(post)' in shell.all)


def starship():
    global label
    label = f'{path} with starship'
    line = {'fish': 'starship init fish | source', 'xonsh': "execx($(starship init xonsh))"}.get(name, f'eval "$(starship init {name})"')
    file = {'fish': '.config/fish/config.fish', 'xonsh': '.xonshrc'}.get(name, f'.{name}rc')
    config = '[character]\nformat = "left> "\n'
    prompts({file: line + '\n', '.config/starship.toml': config})


def tmux():
    """tmux -CC hands the sequences on as they are, which is what the scripts rely on."""
    shell = shutil.which('bash')
    Terminal.read, keep = (lambda self, until=None: keep(self, until or (lambda it: b'133;B' in it))), Terminal.read
    env = {'OPENTERM2_BASH': '1', 'TMUX_TMPDIR': home + '/run', 'SHELL': shell}
    command = f'exec {shell} --rcfile {data}/integration.bash'
    terminal = Terminal(FILES['bash'], env, [path, '-f', '/dev/null', '-CC', 'new-session', command])
    check('-CC hands on the marks', all(it in terminal.all for it in (b'\\033]133;A', b'\\033]133;B', b'ShellIntegrationVersion=1;bash')))
    terminal.type('send-keys false Enter', until=lambda it: b'133;D;1' in it, end='\n')
    check('and the status', b'133;D;1' in terminal.all and base64.b64encode(b'false') in terminal.all)
    subprocess.run([path, 'kill-server'], env=os.environ | env, capture_output=True)
    terminal.close()


label = path
if name == 'tmux':
    tmux()
else:
    basics()
    limits()
    if name in ('bash', 'zsh', 'tcsh'):
        globals()[name]()
    if shutil.which('starship') and name in ('bash', 'zsh', 'fish', 'xonsh') and not (name == 'bash' and version() < (4, 4)):
        starship()
sys.exit(failed)
