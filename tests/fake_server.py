"""A server that does what docs/api.md says, without a terminal: fake_server.py SOCKET, or fake_server.py --terminal COMMAND...
which runs a command in a terminal of its own, and answers the sequences of the utilities. Tests start it.

It has a window with a tab and a session. What is typed there runs `echo` and `seq`, and nothing else does anything. The methods
`fake.event`, `fake.call` and `fake.log` are for tests only: they send an event, call a script's function, and tell what came."""
import base64, copy, json, os, pty, re, select, selectors, socket, sys, time, uuid

COLUMNS, ROWS = 80, 24
KEYS = {'Name': 'Default', 'Foreground Color': '#ffffff', 'Background Color': '#000000', 'Cursor Type': 2, 'Normal Font': 'Monospace 12',
        'Transparency': 0.0, 'Blend': 0.3, 'Badge Text': '', 'Use Tab Color': False, 'Tab Color': None, 'Tags': []}
KINDS = {'title', 'status_bar', 'menu', 'function'}


class Problem(Exception):
    def __init__(self, code, text):
        super().__init__(text)
        self.code = code


def new_id():
    return str(uuid.uuid4()).upper()


def paths(root):
    """The sessions of a tree of panes."""
    return [root['session']] if 'session' in root else [it for child in root['children'] for it in paths(child)]


class Session:
    def __init__(self, profile, command=None, properties=None):
        self.id, self.name, self.profile, self.command = new_id(), profile['name'], profile, command
        self.own, self.variables, self.status = dict(properties or {}), {}, self.no_status()
        self.columns, self.rows, self.buried, self.typed = COLUMNS, ROWS, False, ''
        self.lines, self.overflow, self.selection = [''], 0, []
        self.prompts, self.clippings, self.note, self.coprocess = [], [], {'text': '', 'visible': False, 'collapsed': False}, None

    @staticmethod
    def no_status():
        return {'status': None, 'text_color': None, 'dot_color': None, 'detail': None, 'background_tasks': 0, 'turn_open': None}

    def write(self, text):
        text = text.replace('\r\n', '\n')
        if '\x1b[2J' in text or '\x1bc' in text:
            self.lines, text = [''], re.split('\x1b\\[2J|\x1bc', text)[-1]
        for at, part in enumerate(re.sub('\x1b\\[[0-9;]*[A-Za-z]', '', text).split('\n')):
            if at:
                self.lines.append('')
            self.lines[-1] += part

    def point(self):
        return {'x': len(self.lines[-1]), 'y': self.overflow + len(self.lines) - 1}


class Model:
    def __init__(self):
        self.profiles = [{'id': new_id(), 'name': name, 'properties': KEYS | {'Name': name}} for name in ('Default', 'Second')]
        for it in self.profiles:
            it['properties']['Guid'] = it['id']
        self.main, self.windows, self.sessions, self.variables = self.profiles[0], [], {}, {'user': {}, 'effectiveTheme': 'dark automatic'}
        self.theme, self.broadcast, self.arrangements, self.values, self.active = ['dark', 'automatic'], [], {}, {}, None
        self.presets = {'Dark Background': {'Foreground Color': '#ffffff', 'Background Color': '#000000'},
                        'Light Background': {'Foreground Color': '#000000', 'Background Color': '#ffffff'}}
        self.menu = {'Shell/New Tab': False, 'Shell/Split Vertically': False, 'View/Zoom In on Selection': False, 'Session/Broadcast Input': True}
        self.log, self.clients, self.functions, self.waiting, self.calls, self.tmux = [], [], {}, {}, 0, []
        self.make_window({})
        self.log.clear()

    # ---- What there is ----

    def session_info(self, it):
        window, tab = self.place(it.id)
        return {'id': it.id, 'name': it.name, 'title': it.name, 'columns': it.columns, 'rows': it.rows, 'tty': '/dev/pts/9', 'pid': 4242,
                'profile': it.profile['name'], 'tab': tab and tab['id'], 'window': window and window['id'], 'buried': it.buried}

    def place(self, session):
        for window in self.windows:
            for tab in window['tabs']:
                if session in paths(tab['root']):
                    return window, tab
        return None, None

    def tab_info(self, tab):
        def node(it):
            if 'session' in it:
                return {'session': self.session_info(self.sessions[it['session']])}
            return {'vertical': it['vertical'], 'children': [node(child) for child in it['children']]}
        return {'id': tab['id'], 'title': tab['title'] or self.sessions[tab['active_session']].name, 'active_session': tab['active_session'],
                'root': node(tab['root']), 'minimized': [], 'group': tab['group'], 'tmux_window': tab['tmux'], 'tmux_connection': 'fake' if tab['tmux'] else None}

    def window_info(self, it):
        return {key: it[key] for key in ('id', 'number', 'frame', 'fullscreen', 'active_tab')} | {
            'title': it['title'] or 'openTerm2', 'style': 'normal', 'tabs': [self.tab_info(tab) for tab in it['tabs']]}

    def tree(self):
        window = self.window('active') if self.windows else None
        tab = self.tab('active') if window else None
        return {'windows': [self.window_info(it) for it in self.windows], 'buried': [self.session_info(it) for it in self.sessions.values() if it.buried],
                'broadcast': self.broadcast, 'active': {'app': True, 'window': window and window['id'], 'tab': tab and tab['id'], 'session': tab and tab['active_session']}}

    def session(self, name=None):
        if name in (None, 'active'):
            name = self.tab('active')['active_session'] if self.windows else None
        name = (name or '').rpartition(':')[2]
        if name not in self.sessions:
            raise Problem('not_found', f'there is no session {name}')
        return self.sessions[name]

    def tab(self, name=None):
        if name in (None, 'active'):
            name = self.window('active')['active_tab']
        for window in self.windows:
            for tab in window['tabs']:
                if tab['id'] == name:
                    return tab
        raise Problem('not_found', f'there is no tab {name}')

    def window(self, name=None):
        for it in self.windows:
            if it['id'] == (self.active if name in (None, 'active') else name):
                return it
        raise Problem('not_found', f'there is no window {name}')

    def profile(self, name):
        if not name:
            return self.main
        for it in self.profiles:
            if name in (it['id'], it['name']):
                return it
        raise Problem('not_found', f'there is no profile {name}')

    def group(self, name):
        for window in self.windows:
            for tab in window['tabs']:
                if tab['group'] and tab['group']['id'] == name:
                    return tab['group']
        raise Problem('not_found', f'there is no group {name}')

    # ---- Changes ----

    def make_session(self, about):
        it = Session(self.profile(about.get('profile')), about.get('command'), about.get('properties'))
        self.sessions[it.id] = it
        self.new_prompt(it)
        return it

    def make_tab(self, window, about, index=None, tmux=None):
        it = self.make_session(about)
        tab = {'id': new_id(), 'title': '', 'active_session': it.id, 'root': {'vertical': False, 'children': [{'session': it.id}]}, 'group': None, 'tmux': tmux, 'user': {}}
        window['tabs'].insert(len(window['tabs']) if index is None else index, tab)
        if about.get('select', True):
            window['active_tab'] = tab['id']
        self.emit('session.new', {'session': it.id})
        self.changed()
        return {'window': window['id'], 'tab': tab['id'], 'session': it.id}

    def make_window(self, about, tmux=None):
        window = {'id': new_id(), 'number': len(self.windows), 'title': '', 'frame': {'x': 0, 'y': 0, 'width': 800, 'height': 600}, 'fullscreen': False, 'tabs': [], 'active_tab': None, 'user': {}}
        self.windows.append(window)
        self.active = window['id']
        return self.make_tab(window, about | {'select': True}, tmux=tmux)

    def end(self, session):
        self.emit('session.end', {'session': session})
        self.sessions.pop(session, None)

    def remove(self, root, session):
        """Takes a session out of a tree, with the splits that only one is left in."""
        kept = []
        for child in root['children']:
            if 'children' in child:
                child = self.remove(child, session)
            elif child['session'] == session:
                continue
            if child and 'children' in child and len(child['children']) == 1:
                child = child['children'][0]
            if child:
                kept.append(child)
        root['children'] = kept
        return root if kept else None

    def take_out(self, session):
        _, tab = self.place(session)
        if tab:
            self.remove(tab['root'], session)
            left = paths(tab['root'])
            if left and tab['active_session'] not in left:
                tab['active_session'] = left[0]
        self.tidy()

    def tidy(self):
        for window in self.windows:
            window['tabs'] = [it for it in window['tabs'] if it['root']['children']]
            if window['tabs'] and window['active_tab'] not in [it['id'] for it in window['tabs']]:
                window['active_tab'] = window['tabs'][0]['id']
        self.windows = [it for it in self.windows if it['tabs']]
        if self.windows and self.active not in [it['id'] for it in self.windows]:
            self.active = self.windows[0]['id']

    def changed(self):
        self.emit('layout', self.tree())

    def new_prompt(self, it):
        start = it.point()
        it.write('$ ')
        it.prompts.append({'id': new_id(), 'state': 'editing', 'command': None, 'folder': '/', 'status': None,
                           'prompt_range': {'start': start, 'end': it.point()}, 'command_range': {'start': it.point(), 'end': it.point()},
                           'output_range': {'start': it.point(), 'end': it.point()}})
        self.emit('prompt', {'session': it.id, 'kind': 'prompt', 'prompt': it.prompts[-1]})

    def type(self, it, text):
        for letter in text:
            if letter not in '\r\n':
                it.typed += letter
                it.write(letter)
                continue
            command, it.typed, prompt = it.typed, '', it.prompts[-1]
            prompt['command_range']['end'] = it.point()
            it.write('\n')
            if command.strip():
                words = command.split()
                output = {'echo': lambda: ' '.join(words[1:]), 'seq': lambda: '\n'.join(str(1 + number) for number in range(int(words[1])))}.get(words[0], lambda: None)()
                status = 127 if output is None else 0
                prompt |= {'state': 'running', 'command': command}
                self.emit('prompt', {'session': it.id, 'kind': 'command', 'id': prompt['id'], 'command': command})
                start = it.point()
                it.write((output if output is not None else f'{words[0]}: not found') + '\n')
                prompt |= {'state': 'finished', 'status': status, 'output_range': {'start': start, 'end': it.point()}}
                it.variables['lastCommand'] = command
                self.emit('prompt', {'session': it.id, 'kind': 'end', 'id': prompt['id'], 'status': status})
                self.watch('session', it.id, 'lastCommand', command)
            self.new_prompt(it)
        self.emit('screen', {'session': it.id})

    # ---- Events and calls ----

    def emit(self, event, params):
        for client in self.clients:
            for number, about in client.subscriptions.items():
                if about['event'] == event and self.fits(about, params):
                    client.send({'event': event, 'subscription': number, 'params': params})

    def fits(self, about, params):
        active = lambda scope: {'session': self.session, 'tab': self.tab, 'window': self.window}[scope]('active')
        wanted = about.get('session', 'all')
        if wanted == 'active':
            wanted = active('session').id
        if 'session' in params and wanted not in ('all', None, params['session']):
            return False
        if about['event'] == 'variable':
            name = about.get('id') or 'all'
            if name == 'active':
                found = active(about['scope'])
                name = found.id if about['scope'] == 'session' else found['id']
            return (about['scope'], about['name']) == (params['scope'], params['name']) and name in ('all', params['id'])
        if about['event'] == 'prompt':
            return params['kind'] in (about.get('kinds') or ('prompt', 'command', 'end'))
        if about['event'] == 'custom':
            return about['id'] == params['id']
        if about['event'] == 'keystroke':
            return about.get('advanced') or params['kind'] == 'down'
        return True

    def watch(self, scope, name, variable, value):
        self.emit('variable', {'scope': scope, 'id': name, 'name': variable, 'value': value})

    def variable(self, scope, name, path):
        """The value of a path like tab.title, where a scope is session, tab, window or app."""
        first, _, rest = path.partition('.')
        if scope == 'session':
            it = self.session(name)
            window, tab = self.place(it.id)
            if first == 'tab' and tab and rest:
                return self.variable('tab', tab['id'], rest)
            known = {'id': it.id, 'name': it.name, 'autoName': it.name, 'presentationName': it.name, 'profileName': it.profile['name'], 'columns': it.columns, 'rows': it.rows,
                     'path': '/', 'hostname': 'localhost', 'username': 'me', 'jobName': 'sh', 'pid': 4242, 'jobPid': 4242, 'tty': '/dev/pts/9', 'status': it.status['status'],
                     'badge': it.own.get('Badge Text', ''), 'mouseReportingMode': -1} | it.variables
            if first == 'session':
                return self.variable(scope, name, rest)
        elif scope == 'tab':
            it = self.tab(name)
            window = next(window for window in self.windows if it in window['tabs'])
            if first == 'currentSession' and rest:
                return self.variable('session', it['active_session'], rest)
            if first == 'window' and rest:
                return self.variable('window', window['id'], rest)
            known = {'id': it['id'], 'title': self.tab_info(it)['title'], 'titleOverride': it['title'], 'user': it['user']}
        elif scope == 'window':
            it = self.window(name)
            if first == 'currentTab' and rest:
                return self.variable('tab', it['active_tab'], rest)
            known = {'id': it['id'], 'title': it['title'], 'number': it['number'], 'style': 'normal', 'frame': list(it['frame'].values()), 'user': it['user']}
        else:
            known = self.variables | {'pid': os.getpid(), 'localhostName': 'localhost'}
        if first == 'iterm2' and scope != 'app':
            return self.variable('app', None, rest)
        if first == 'user':
            return known.get('user', {}).get(rest)
        return known.get(path)

    def set_variable(self, scope, name, path, value):
        if not path.startswith('user.'):
            raise Problem('invalid', 'the name of a variable has to begin with user.')
        place = {'session': lambda: self.session(name).variables, 'tab': lambda: self.tab(name), 'window': lambda: self.window(name), 'app': lambda: self.variables}[scope]()
        place = place.setdefault('user', {})
        if place.get(path[5:]) != value:
            place[path[5:]] = value
            self.watch(scope, None if scope == 'app' else self.session(name).id if scope == 'session' else name, path, value)

    def evaluate(self, text, scope, name, answer):
        """Function calls with strings, numbers, lists and paths. `answer` gets the result, maybe later."""
        for call in split(text, ';'):
            found = re.fullmatch(r'\s*([\w.]+)\((.*)\)\s*', call, re.S)
            if not found:
                raise Problem('invalid', f'this is no call of a function: {call}')
            params = {}
            for part in filter(str.strip, split(found[2], ',')):
                key, _, value = part.partition(':')
                params[key.strip()] = self.value(value.strip(), scope, name)
            result = self.call(found[1], params, scope, name, answer)
        return result

    def value(self, text, scope, name):
        if text.startswith('"'):
            text = re.sub(r'(?<!\\)\\\(([^)]*)\)', lambda it: str(self.variable(scope, name, it[1].rstrip('?')) or ''), text)
            return json.loads(text.replace('\\\\(', '\\('.replace('\\', '\\\\')))
        if text.startswith('['):
            return [self.value(it.strip(), scope, name) for it in split(text[1:-1], ',') if it.strip()]
        try:
            return json.loads(text)
        except ValueError:
            pass
        found = self.variable(scope, name, text.rstrip('?'))
        if found is None and not text.endswith('?'):
            raise Problem('failed', f'there is no variable {text}')
        return found

    def call(self, name, params, scope, place, answer):
        if name.startswith('iterm2.'):
            if name in ('iterm2.alert', 'iterm2.get_string', 'iterm2.get_poly_modal_alert'):
                if name == 'iterm2.alert':
                    return 1000
                if name == 'iterm2.get_string':
                    return params['defaultValue'] or 'typed'
                return {'button': (params['buttons'] or [None])[0], 'tf_text': (params['textFieldParams'] + ['', ''])[1], 'checks': params['checkboxes'], 'combo': params['comboboxDefault']}
            if name == 'iterm2.move_session_beside':
                self.take_out(params['session'])
                made = self.do_session_split(None, None, params['destination'], params['side'] in ('left', 'right'), params['side'] in ('left', 'above'))
                self.sessions.pop(made['session'])
                tab = self.tab(next(tab['id'] for it in self.windows for tab in it['tabs'] if made['session'] in paths(tab['root'])))
                def swap(root):
                    for it in root['children']:
                        it.update({'session': params['session']} if it.get('session') == made['session'] else {})
                        if 'children' in it:
                            swap(it)
                swap(tab['root'])
                tab['active_session'] = params['session']
                return None
            if name == 'iterm2.count':
                return len(params['array'])
            raise Problem('unsupported', f'the fake server has no {name}')
        found = [it for key, it in self.functions.items() if key[0] == name]
        found = [it for it in found if set(params) <= set(it['parameters']) and set(it['parameters']) - set(it.get('defaults') or {}) <= set(params) | {'knobs'}]
        if not found:
            raise Problem('not_found', f'there is no function {name}({", ".join(params)})')
        it = found[0]
        for key, path in (it.get('defaults') or {}).items():
            if key not in params:
                params[key] = self.value(path, scope, place)
        if it.get('role') == 'status_bar':
            params['knobs'] = {knob['key']: knob['value'] for knob in it['component']['knobs']}
        self.calls += 1
        window, tab = self.place(self.session(place).id) if scope == 'session' else (None, None)
        self.waiting[self.calls] = answer
        it['client'].send({'call': self.calls, 'name': name, 'params': params, 'session': self.session(place).id if scope == 'session' else None,
                           'tab': tab and tab['id'], 'window': window and window['id']})
        return LATER

    # ---- Methods ----

    def handle(self, client, message):
        if 'call' in message:
            answer = self.waiting.pop(message['call'], None)
            if answer:
                answer({'error': message['error'], 'code': 'failed'} if 'error' in message else {'result': message.get('result')})
            return
        number, method, params = message.get('id'), str(message.get('method')), message.get('params') or {}
        answer = lambda it, wrap=False: client.send({'id': number} | it)
        if not method.startswith('fake.'):
            self.log.append([method, copy.deepcopy(params)])
        try:
            if client.is_terminal:
                if method in ('register', 'keys.filter', 'transaction.begin'):
                    raise Problem('unsupported', f'{method} needs a socket')
                if method.startswith('session.') and 'session' not in params:
                    params['session'] = client.session
            found = getattr(self, 'do_' + method.replace('.', '_'), None)
            if not found:
                raise Problem('unsupported', f'there is no method {method}')
            result = found(client, answer, **{re.sub('^(type|id|client)$', r'\1_', key): value for key, value in params.items()})
            if result is not LATER:
                answer({'result': {} if result is None else result})
            if method == 'subscribe' and os.environ.get('EMIT'):
                self.emit('variable', {'id': client.session} | json.loads(os.environ['EMIT']))
        except Problem as problem:
            answer({'error': str(problem), 'code': problem.code})
        except (TypeError, KeyError, ValueError, AttributeError, IndexError) as problem:
            answer({'error': f'{method}: {type(problem).__name__}: {problem}', 'code': 'invalid'})

    def do_hello(self, client, answer, **_):
        return {'app': 'openTerm2', 'version': '0.1.0', 'protocol': 1, 'pid': os.getpid()}

    def do_subscribe(self, client, answer, events, **_):
        numbers = []
        for it in events:
            it = {'event': it} if isinstance(it, str) else it
            if it['event'] not in ('session.new', 'session.end', 'layout', 'focus', 'broadcast', 'variable', 'prompt', 'screen', 'keystroke', 'custom'):
                raise Problem('invalid', f'there is no event {it["event"]}')
            client.last += 1
            client.subscriptions[client.last] = it
            numbers.append(client.last)
        return {'subscriptions': numbers}

    def do_unsubscribe(self, client, answer, subscriptions, **_):
        for it in subscriptions:
            client.subscriptions.pop(it, None)

    def do_register(self, client, answer, name, parameters, **more):
        if more.get('role', 'function') not in KINDS or not re.fullmatch(r'\w+', name):
            raise Problem('invalid', 'a function needs a name of letters, and one of the roles')
        self.functions[name, tuple(sorted(parameters))] = more | {'name': name, 'parameters': parameters, 'client': client}

    def do_unregister(self, client, answer, name, **_):
        self.functions = {key: it for key, it in self.functions.items() if key[0] != name}

    def do_transaction_begin(self, client, answer, **_): client.in_transaction = True
    def do_transaction_end(self, client, answer, **_): client.in_transaction = False
    def do_app_list(self, client, answer, **_): return self.tree()
    def do_app_activate(self, client, answer, **_): self.emit('focus', {'app': True})
    def do_app_hide(self, client, answer, **_): self.emit('focus', {'app': False})
    def do_app_quit(self, client, answer, **_): pass
    def do_app_get_theme(self, client, answer, **_): return {'theme': self.theme}

    def do_app_set_theme(self, client, answer, theme, **_):
        self.theme = ['dark', 'automatic'] if theme == 'automatic' else [theme.removesuffix('-hc')] + (['highContrast'] if theme.endswith('-hc') else [])
        self.variables['effectiveTheme'] = ' '.join(self.theme)
        self.watch('app', None, 'effectiveTheme', ' '.join(self.theme))

    def do_app_get_variable(self, client, answer, name, **_): return {'value': self.variable('app', None, name)}
    def do_app_set_variable(self, client, answer, name, value=None, **_): self.set_variable('app', None, name, value)

    def do_app_invoke(self, client, answer, invocation, session=None, tab=None, window=None, **_):
        scope, name = ('session', session) if session else ('tab', tab) if tab else ('window', window) if window else ('app', None)
        result = self.evaluate(invocation, scope, name, lambda it: answer(it if 'error' in it else {'result': it}))
        return LATER if result is LATER else {'result': result}

    def do_app_notify(self, client, answer, title, body, **_): pass

    def do_app_apply_layout(self, client, answer, tabs=(), close_sessions=(), close_tabs=(), close_windows=(), **_):
        seen, affected = set(), {it['tab_id'] for it in tabs}
        def look(it, where, parent=None):
            if 'session_id' in it:
                name = self.session(it['session_id']).id
                if name in seen:
                    raise Problem('invalid', f'{where}: the session is there twice')
                if self.place(name)[1]['id'] not in affected:
                    raise Problem('invalid', f'{where}: the tab that loses this session is not in the list')
                seen.add(name)
            elif 'new_session' in it:
                self.profile(it['new_session']['profile'])
            elif len(it.get('children', [])) < 2 or it.get('vertical', False) == parent:
                raise Problem('invalid', f'{where}: a split needs two children, and none in the same direction')
            else:
                [look(child, f'{where}.children[{at}]', it.get('vertical', False)) for at, child in enumerate(it['children'])]
        def make(it):
            if 'session_id' in it:
                return {'session': it['session_id']}
            if 'new_session' in it:
                return {'session': self.make_session(it['new_session']).id}
            return {'vertical': it.get('vertical', False), 'children': [make(child) for child in it['children']]}
        for at, it in enumerate(tabs):
            self.tab(it['tab_id'])
            look(it['root'], f'tabs[{at}].root')
        for it in tabs:
            tab, root = self.tab(it['tab_id']), make(it['root'])
            tab['root'] = root if 'children' in root else {'vertical': False, 'children': [root]}
            if tab['active_session'] not in paths(tab['root']):
                tab['active_session'] = paths(tab['root'])[0]
        [self.do_session_close(client, answer, it) for it in close_sessions]
        [self.do_tab_close(client, answer, it) for it in close_tabs]
        [self.do_window_close(client, answer, it) for it in close_windows]
        self.changed()

    def do_window_list(self, client, answer, **_): return {'windows': [self.window_info(it) for it in self.windows]}
    def do_window_create(self, client, answer, **about): return self.make_window(about)

    def do_window_close(self, client, answer, window=None, **_):
        for tab in list(self.window(window)['tabs']):
            self.do_tab_close(client, answer, tab['id'])

    def do_window_activate(self, client, answer, window=None, **_):
        self.active = self.window(window)['id']
        self.emit('focus', {'window': self.active, 'reason': 'key'})

    def do_window_get_frame(self, client, answer, window=None, **_): return self.window(window)['frame']
    def do_window_set_frame(self, client, answer, window=None, **frame): self.window(window)['frame'].update({key: value for key, value in frame.items() if key in ('x', 'y', 'width', 'height')})
    def do_window_get_fullscreen(self, client, answer, window=None, **_): return {'fullscreen': self.window(window)['fullscreen']}

    def do_window_set_fullscreen(self, client, answer, fullscreen, window=None, **_):
        it = self.window(window)
        it['fullscreen'] = not it['fullscreen'] if fullscreen == 'toggle' else bool(fullscreen)

    def do_window_set_title(self, client, answer, title, window=None, **_): self.window(window)['title'] = title

    def do_window_set_tabs(self, client, answer, tabs, window=None, **_):
        window, moved = self.window(window), [self.tab(it) for it in tabs]
        for it in self.windows:
            it['tabs'] = [tab for tab in it['tabs'] if tab not in moved]
        window['tabs'][:0] = moved
        self.tidy()
        self.changed()

    def do_window_get_variable(self, client, answer, name, window=None, **_): return {'value': self.variable('window', window, name)}
    def do_window_set_variable(self, client, answer, name, value=None, window=None, **_): self.set_variable('window', self.window(window)['id'], name, value)

    def do_tab_list(self, client, answer, window=None, **_):
        return {'tabs': [self.tab_info(tab) | {'window': it['id']} for it in ([self.window(window)] if window else self.windows) for tab in it['tabs']]}

    def do_tab_create(self, client, answer, window=None, index=None, **about): return self.make_tab(self.window(window), about, index)

    def do_tab_close(self, client, answer, tab=None, **_):
        tab = self.tab(tab)
        for it in paths(tab['root']):
            self.end(it)
        tab['root']['children'] = []
        self.tidy()
        self.changed()

    def do_tab_activate(self, client, answer, tab=None, front=True, **_):
        tab = self.tab(tab)
        window = next(it for it in self.windows if tab in it['tabs'])
        window['active_tab'] = tab['id']
        self.emit('focus', {'tab': tab['id']})
        if front:
            self.do_window_activate(client, answer, window['id'])

    def do_tab_move(self, client, answer, index, tab=None, window=None, **_):
        tab = self.tab(tab)
        to = self.window(window) if window else next(it for it in self.windows if tab in it['tabs'])
        for it in self.windows:
            it['tabs'] = [other for other in it['tabs'] if other is not tab]
        to['tabs'].insert(index, tab)
        self.tidy()
        self.changed()

    def do_tab_to_window(self, client, answer, tab=None, **_):
        tab = self.tab(tab)
        made = self.make_window({})
        self.do_window_set_tabs(client, answer, [tab['id']], made['window'])
        self.do_tab_close(client, answer, made['tab'])
        return {'window': made['window']}

    def do_tab_set_title(self, client, answer, title, tab=None, **_): self.tab(tab)['title'] = title

    def do_tab_select_pane(self, client, answer, direction, tab=None, **_):
        tab = self.tab(tab)
        all_ = paths(tab['root'])
        at = all_.index(tab['active_session']) + {'left': -1, 'above': -1, 'right': 1, 'below': 1}[direction]
        if not 0 <= at < len(all_):
            return {'session': None}
        tab['active_session'] = all_[at]
        self.emit('focus', {'session': all_[at]})
        return {'session': all_[at]}

    def do_tab_set_sizes(self, client, answer, sizes, tab=None, **_):
        for name, size in sizes.items():
            it = self.session(name)
            it.columns, it.rows = size['columns'], size['rows']
        self.changed()

    def do_tab_get_variable(self, client, answer, name, tab=None, **_): return {'value': self.variable('tab', tab, name)}
    def do_tab_set_variable(self, client, answer, name, value=None, tab=None, **_): self.set_variable('tab', self.tab(tab)['id'], name, value)

    def do_tab_group_create(self, client, answer, name, tabs, window=None, color=None, **_):
        window, group = self.window(window), {'id': new_id(), 'name': name, 'color': color or '#808080', 'collapsed': False}
        members = [self.tab(it) for it in tabs]
        if not members or any(it not in window['tabs'] for it in members):
            raise Problem('invalid', 'a group needs tabs of this window')
        for it in members:
            it['group'] = group
        window['tabs'].sort(key=lambda it: it['group'] is not group)
        self.changed()
        return {'group': group}

    def do_tab_group_add(self, client, answer, group, tab=None, **_): self.tab(tab)['group'] = self.group(group); self.changed()
    def do_tab_group_remove(self, client, answer, tab=None, **_): self.tab(tab)['group'] = None; self.changed()
    def do_tab_group_set_name(self, client, answer, group, name, **_): self.group(group)['name'] = name
    def do_tab_group_set_color(self, client, answer, group, color, **_): self.group(group)['color'] = color

    def do_tab_group_set_collapsed(self, client, answer, group, collapsed, **_):
        it = self.group(group)
        window = next(window for window in self.windows if any(tab['group'] is it for tab in window['tabs']))
        it['collapsed'] = collapsed and any(tab['group'] is not it for tab in window['tabs'])
        return {'collapsed': it['collapsed']}

    def do_session_list(self, client, answer, format=None, **_):
        shown = [self.session_info(it) for it in self.sessions.values()]
        for it in shown if format is not None else []:
            it['formatted'] = re.sub(r'\\\(([^)]*)\)', lambda found: str(self.variable('session', it['id'], found[1]) or ''), format)
        return {'sessions': shown}

    def do_session_activate(self, client, answer, session=None, select_tab=True, front=True, **_):
        it = self.session(session)
        it.buried = False
        window, tab = self.place(it.id)
        tab['active_session'] = it.id
        self.emit('focus', {'session': it.id})
        if select_tab:
            self.do_tab_activate(client, answer, tab['id'], front)

    def do_session_send_text(self, client, answer, text, session=None, broadcast=True, **_):
        it = self.session(session)
        others = next((domain for domain in self.broadcast if it.id in domain), []) if broadcast else []
        for name in dict.fromkeys([it.id, *others]):
            self.type(self.sessions[name], text)

    def do_session_inject(self, client, answer, data, session=None, **_):
        it = self.session(session)
        it.write(base64.b64decode(data).decode())
        self.emit('screen', {'session': it.id})

    def do_session_read(self, client, answer, session=None, first=None, count=None, cells=False, **_):
        it = self.session(session)
        scrollback = max(0, len(it.lines) - it.rows)
        first = it.overflow + scrollback if first is None else max(first, it.overflow)
        some = it.lines[first - it.overflow:][:it.rows if count is None else count]
        lines = [{'text': text.rstrip(), 'wrapped': False} | ({'cells': list(text.rstrip())} if cells else {}) for text in some]
        return {'first': first, 'lines': lines, 'cursor': it.point(), 'columns': it.columns, 'rows': it.rows, 'scrollback': scrollback, 'overflow': it.overflow}

    def do_session_line_info(self, client, answer, session=None, **_):
        it = self.session(session)
        scrollback = max(0, len(it.lines) - it.rows)
        return {'rows': it.rows, 'scrollback': scrollback, 'overflow': it.overflow, 'first_visible': it.overflow + scrollback}

    def do_session_clear(self, client, answer, session=None, **_):
        it = self.session(session)
        it.lines = it.lines[-1:]

    def do_session_copy(self, client, answer, session=None, **_): return {'text': self.selected(self.session(session), self.session(session).selection)}

    def do_session_split(self, client, answer, session=None, vertical=False, before=False, **about):
        old = self.session(session)
        it, (_, tab) = self.make_session({'profile': old.profile['id']} | {key: value for key, value in about.items() if value is not None}), self.place(old.id)
        def put(root):
            for at, child in enumerate(root['children']):
                if child.get('session') == old.id:
                    pair = [{'session': it.id}, child] if before else [child, {'session': it.id}]
                    if len(root['children']) == 1 or root['vertical'] == vertical:
                        root['vertical'] = vertical
                        root['children'][at:at + 1] = pair
                    else:
                        root['children'][at] = {'vertical': vertical, 'children': pair}
                    return
                if 'children' in child:
                    put(child)
        put(tab['root'])
        tab['active_session'] = it.id
        self.emit('session.new', {'session': it.id})
        self.changed()
        return {'session': it.id}

    def do_session_close(self, client, answer, session=None, **_):
        it = self.session(session)
        self.take_out(it.id)
        self.end(it.id)
        self.changed()

    def do_session_restart(self, client, answer, session=None, only_if_ended=False, **_):
        self.session(session)
        if only_if_ended:
            raise Problem('failed', 'the session still runs')

    def do_session_bury(self, client, answer, session=None, buried=True, **_):
        it = self.session(session)
        it.buried = buried
        if buried:
            self.take_out(it.id)
        else:
            self.window()['tabs'].append({'id': new_id(), 'title': '', 'active_session': it.id, 'root': {'vertical': False, 'children': [{'session': it.id}]}, 'group': None, 'tmux': None, 'user': {}})
        self.changed()

    def do_session_resize(self, client, answer, columns, rows, session=None, **_):
        it = self.session(session)
        it.columns, it.rows = columns, rows
        self.watch('session', it.id, 'columns', columns)
        self.changed()

    def do_session_set_name(self, client, answer, name, session=None, **_):
        it = self.session(session)
        it.name = name
        self.watch('session', it.id, 'name', name)

    def do_session_get_variable(self, client, answer, session=None, name=None, names=None, **_):
        it = self.session(session)
        if names is not None:
            return {'values': {name: self.variable('session', it.id, name) for name in names}}
        return {'value': self.variable('session', it.id, name)}

    def do_session_set_variable(self, client, answer, name, value=None, session=None, **_): self.set_variable('session', self.session(session).id, name, value)

    def do_session_get_profile(self, client, answer, session=None, **_):
        it = self.session(session)
        return {'id': it.profile['id'], 'name': it.profile['name'], 'properties': it.profile['properties'] | it.own}

    def do_session_set_profile(self, client, answer, profile, session=None, **_):
        it = self.session(session)
        it.profile, it.own = self.profile(profile), {}

    def do_session_get_property(self, client, answer, names, session=None, **_):
        it = self.session(session)
        return {'values': {name: (it.profile['properties'] | it.own).get(name) for name in names}}

    def do_session_set_property(self, client, answer, properties, session=None, **_): self.session(session).own.update(properties)
    def do_session_get_status(self, client, answer, session=None, **_): return self.session(session).status

    def do_session_set_status(self, client, answer, session=None, if_turn_open=None, if_background_tasks=None, background_tasks_delta=None, **about):
        it = self.session(session)
        if 'then_status' in about and 'expires_on' not in about or 'background_tasks' in about and background_tasks_delta is not None:
            raise Problem('invalid', 'these options do not go together')
        status = it.status
        if if_turn_open not in (None, bool(status['turn_open'])) or if_background_tasks not in (None, status['background_tasks']):
            return status | {'applied': False}
        for key in ('status', 'text_color', 'dot_color', 'detail'):
            if key in about:
                status[key] = about[key] or None
        for key in ('background_tasks', 'turn_open'):
            if key in about:
                status[key] = about[key]
        status['background_tasks'] = max(0, status['background_tasks'] + (background_tasks_delta or 0))
        self.watch('session', it.id, 'status', status['status'])
        return status | {'applied': True}

    def do_session_for_tmux_pane(self, client, answer, socket, pid, pane, **_): return {'session': self.session('active').id if (pid, pane) == (1, 5) else None}

    def do_session_add_clipping(self, client, answer, type_, title, detail, session=None, **_):
        self.session(session).clippings.append({'id': new_id(), 'type': type_, 'title': title, 'detail': detail})
        return {'id': self.session(session).clippings[-1]['id']}

    def do_session_list_clippings(self, client, answer, session=None, **_): return {'clippings': self.session(session).clippings}

    def do_session_delete_clipping(self, client, answer, id_, session=None, **_):
        it = self.session(session)
        if id_ not in [each['id'] for each in it.clippings]:
            raise Problem('not_found', f'there is no clipping {id_}')
        it.clippings = [each for each in it.clippings if each['id'] != id_]

    def do_session_archive_clippings(self, client, answer, session=None, **_): self.session(session).clippings = []
    def do_session_get_note(self, client, answer, session=None, **_): return self.session(session).note
    def do_session_set_note(self, client, answer, session=None, **about): self.session(session).note.update(about)
    def do_session_annotate(self, client, answer, range, text, session=None, **_): self.session(session)

    def do_session_get_coprocess(self, client, answer, session=None, **_): return {'command': self.session(session).coprocess}

    def do_session_run_coprocess(self, client, answer, command, session=None, **_):
        it = self.session(session)
        started, it.coprocess = it.coprocess is None, it.coprocess or command
        return {'started': started}

    def do_session_stop_coprocess(self, client, answer, session=None, **_):
        it = self.session(session)
        stopped, it.coprocess = it.coprocess is not None, None
        return {'stopped': stopped}

    def selected(self, it, selections):
        texts = []
        for each in selections:
            start, end = each['range']['start'], each['range']['end']
            lines = it.lines[start['y'] - it.overflow:end['y'] - it.overflow + 1]
            if lines:
                lines[-1] = lines[-1][:end['x']]
                lines[0] = lines[0][start['x']:]
            texts.append('\n'.join(lines))
        return '\n'.join(texts)

    def do_selection_get(self, client, answer, session=None, **_):
        it = self.session(session)
        return {'selections': it.selection, 'text': self.selected(it, it.selection)}

    def do_selection_set(self, client, answer, selections, session=None, **_): self.session(session).selection = selections
    def do_selection_text(self, client, answer, selections, session=None, **_): return {'text': self.selected(self.session(session), selections)}

    def do_prompt_list(self, client, answer, session=None, first=None, last=None, **_):
        names = [it['id'] for it in self.session(session).prompts]
        return {'prompts': names[names.index(first) if first else 0:names.index(last) + 1 if last else None]}

    def do_prompt_get(self, client, answer, session=None, id_=None, **_):
        return {'prompt': next((it for it in reversed(self.session(session).prompts) if id_ in (None, it['id'])), None)}

    def do_profile_list(self, client, answer, ids=None, names=None, **_):
        shown = self.profiles if ids is None else [self.profile(it) for it in ids]
        return {'profiles': [{'id': it['id'], 'name': it['name'], 'is_default': it is self.main, 'properties': {key: value for key, value in it['properties'].items() if names is None or key in names}} for it in shown]}

    def do_profile_set(self, client, answer, profile, properties, **_):
        it = self.profile(profile)
        it['properties'].update(properties)
        it['name'] = it['properties']['Name']

    def do_profile_create(self, client, answer, name, copy=None, properties=None, **_):
        it = {'id': new_id(), 'name': name, 'properties': self.profile(copy)['properties'] | (properties or {}) | {'Name': name}}
        it['properties']['Guid'] = it['id']
        self.profiles.append(it)
        return {'id': it['id']}

    def do_profile_delete(self, client, answer, profile, **_): self.profiles.remove(self.profile(profile))
    def do_profile_make_default(self, client, answer, profile, **_): self.main = self.profile(profile)
    def do_color_preset_list(self, client, answer, **_): return {'presets': list(self.presets)}

    def do_color_preset_get(self, client, answer, name, **_):
        if name not in self.presets:
            raise Problem('not_found', f'there is no preset {name}')
        return {'name': name, 'colors': self.presets[name]}

    def do_preferences_get(self, client, answer, keys, **_): return {'values': {key: self.values.get(key) for key in keys}}
    def do_preferences_set(self, client, answer, values, **_): self.values.update(values)
    def do_arrangement_list(self, client, answer, **_): return {'arrangements': list(self.arrangements)}
    def do_arrangement_save(self, client, answer, name, window=None, **_): self.arrangements[name] = window

    def do_arrangement_restore(self, client, answer, name, window=None, **_):
        if name not in self.arrangements:
            raise Problem('not_found', f'there is no arrangement {name}')
        self.make_tab(self.window(window), {}) if window else self.make_window({})

    def do_arrangement_delete(self, client, answer, name, **_):
        if self.arrangements.pop(name, self) is self:
            raise Problem('not_found', f'there is no arrangement {name}')

    def do_broadcast_get(self, client, answer, **_): return {'domains': self.broadcast}

    def do_broadcast_set(self, client, answer, domains, **_):
        self.broadcast = [[self.session(it).id for it in domain] for domain in domains]
        if len(sum(self.broadcast, [])) != len(set(sum(self.broadcast, []))):
            raise Problem('invalid', 'a session can be in one list only')
        self.emit('broadcast', {'domains': self.broadcast})

    def item(self, name):
        plain = lambda it: it.lower().replace('…', '')
        found = [it for it in self.menu if plain(name) in (plain(it), plain(it).rpartition('/')[2])]
        if len(found) != 1:
            raise Problem('not_found', f'there is no menu item {name}')
        return found[0]

    def do_menu_list(self, client, answer, **_): return {'items': [{'id': it, 'enabled': True, 'checked': value} for it, value in self.menu.items()]}
    def do_menu_select(self, client, answer, item, **_): self.item(item)
    def do_menu_state(self, client, answer, item, **_): return {'checked': self.menu[self.item(item)], 'enabled': True}

    def do_keys_filter(self, client, answer, patterns, session=None, **_):
        client.last += 1
        client.filters[client.last] = patterns
        return {'filter': client.last}

    def do_keys_unfilter(self, client, answer, filter, **_): client.filters.pop(filter, None)
    def do_tmux_list(self, client, answer, **_): return {'connections': [{'id': 'fake', 'session': next(iter(self.sessions))}]}

    def do_tmux_send(self, client, answer, connection, command, **_):
        if connection != 'fake':
            raise Problem('not_found', f'there is no connection {connection}')
        if command.startswith('bad'):
            raise Problem('failed', 'unknown command: bad')
        return {'output': f'did {command}'}

    def do_tmux_create_window(self, client, answer, connection, window=None, **_):
        self.tmux.append(f'@{len(self.tmux) + 1}')
        return self.make_tab(self.window(window), {}, tmux=self.tmux[-1]) if window else self.make_window({}, self.tmux[-1])

    def do_tmux_set_window_visible(self, client, answer, connection, tmux_window, visible, **_): pass
    def do_tool_register(self, client, answer, name, id_, url, **_): pass
    def do_status_bar_popover(self, client, answer, id_, session, html, width, height, **_): self.session(session)
    def do_status_bar_set_unread(self, client, answer, id_, count, **_): pass

    # ---- For tests ----

    def do_fake_event(self, client, answer, event, params, **_):
        if event == 'keystroke' and 'session' not in params:
            params['session'] = self.session().id
        self.emit(event, params)

    def do_fake_call(self, client, answer, name, params=None, session=None, **_):
        result = self.call(name, params or {}, 'session', self.session(session).id, lambda it: answer(it if 'error' in it else {'result': it}))
        return LATER if result is LATER else {'result': result}

    def do_fake_log(self, client, answer, **_): return {'log': self.log}
    def do_fake_functions(self, client, answer, **_): return {'functions': [{key: value for key, value in it.items() if key != 'client'} for it in self.functions.values()]}


LATER = object()


def split(text, letter):
    """Splits at a letter that isn't in quotes or brackets."""
    parts, depth, is_quoted, at = [''], 0, False, 0
    while at < len(text):
        it = text[at]
        if it == '\\':
            parts[-1] += text[at:at + 2]
            at += 2
            continue
        if it == '"':
            is_quoted = not is_quoted
        elif not is_quoted:
            depth += (it in '([') - (it in ')]')
        if it == letter and not is_quoted and not depth:
            parts.append('')
        else:
            parts[-1] += it
        at += 1
    return parts


class Client:
    is_terminal, session, in_transaction = False, None, False

    def __init__(self, send):
        self.write, self.subscriptions, self.filters, self.last, self.rest = send, {}, {}, 0, b''

    def send(self, message):
        self.write(json.dumps(message, ensure_ascii=False).encode() + b'\n')


def serve(path):
    os.makedirs(os.path.dirname(os.path.abspath(path)), mode=0o700, exist_ok=True)
    if os.path.exists(path):
        os.unlink(path)
    model, all_, server = Model(), selectors.DefaultSelector(), socket.socket(socket.AF_UNIX)
    server.bind(path)
    os.chmod(path, 0o600)
    server.listen()
    all_.register(server, selectors.EVENT_READ)
    while True:
        for key, _ in all_.select():
            if key.fileobj is server:
                connection, _ = server.accept()
                client = Client(lambda data, connection=connection: send(connection, data))
                model.clients.append(client)
                all_.register(connection, selectors.EVENT_READ, client)
                continue
            client = key.data
            try:
                data = key.fileobj.recv(1 << 16)
            except OSError:
                data = b''
            if not data:
                all_.unregister(key.fileobj)
                key.fileobj.close()
                model.clients.remove(client)
                model.functions = {name: it for name, it in model.functions.items() if it['client'] is not client}
                continue
            *lines, client.rest = (client.rest + data).split(b'\n')
            for line in lines:
                try:
                    message = json.loads(line)
                except ValueError:
                    client.send({'id': None, 'error': 'this is no JSON', 'code': 'invalid'})
                    continue
                model.handle(client, message)


def send(connection, data):
    try:
        connection.sendall(data)
    except OSError:
        pass


def terminal(command):
    """Runs a command in a terminal, and answers what it asks. All it has written goes to standard output, as it is."""
    model = Model()
    pid, fd = pty.fork()
    if not pid:
        os.execvp(command[0], command)
    coded = lambda name, text: b'\x1b]1337;%s=%s\x1b\\' % (name, base64.b64encode(text))
    client = Client(lambda data: os.write(fd, coded(b'Rpc', data.rstrip(b'\n'))))
    client.is_terminal, client.session = True, next(iter(model.sessions))
    model.clients.append(client)
    rest, limit = b'', time.time() + float(os.environ.get('LIMIT', 20))
    is_deaf = os.environ.get('DEAF')
    while time.time() < limit:
        if not select.select([fd], [], [], 0.2)[0]:
            continue
        try:
            data = os.read(fd, 1 << 16)
        except OSError:
            break
        if not data:
            break
        sys.stdout.buffer.write(data)
        rest = (rest + data).replace(b'\x1bPtmux;', b'').replace(b'\x1b\x1b', b'\x1b')
        while found := re.search(rb'\x1b\]1337;(\w+)(?:=([^\x07\x1b]*))?(?:\x07|\x1b\\)|\x1b\[(>0?q|5n|0?c)', rest):
            rest = rest[found.end():]
            name, value = found[1] or found[3], found[2] or b''
            if name == b'5n':
                os.write(fd, b'\x1b[0n')
            elif name in (b'c', b'0c'):
                os.write(fd, b'\x1b[?62;22c')
            elif is_deaf:
                pass
            elif name in (b'>q', b'>0q'):
                os.write(fd, b'\x1bP>|openTerm2 0.1\x1b\\')
            elif name == b'Rpc':
                model.handle(client, json.loads(base64.b64decode(value)))
            elif name == b'ReportVariable':
                found = model.variable('session', client.session, base64.b64decode(value).decode())
                os.write(fd, coded(b'ReportVariable', ('' if found is None else str(found)).encode()))
            elif name == b'RequestUpload':
                files = os.environ.get('UPLOAD')
                os.write(fd, b'ok\n' if files else b'abort\n')
                if files:
                    with open(files, 'rb') as file:
                        for line in re.findall(b'.{1,1000}', base64.b64encode(file.read())):
                            os.write(fd, line + b'\n')
                    os.write(fd, b'\n')
    else:
        os.kill(pid, 9)
    os.close(fd)
    sys.stdout.flush()
    return os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1])


if __name__ == '__main__':
    if sys.argv[1:2] == ['--terminal']:
        sys.exit(terminal(sys.argv[2:]))
    serve(sys.argv[1])
