"""openTerm2 itself: its windows, and what is active."""
import json, weakref

from .broadcast import BroadcastDomain
from .connection import RPCException
from .session import Session, Splitter
from .tab import Tab
from .tabgroup import TabGroup
from .util import Frame, Point, Size
from .window import CreateWindowException, Window


async def async_get_app(connection, create_if_needed=True):
    """The one App of a connection. It keeps itself up to date."""
    if connection.app is None and create_if_needed:
        app = App(connection)
        await connection.async_subscribe(app._update, 'layout')
        await connection.async_subscribe(app._focus, 'focus')
        await connection.async_subscribe(app._broadcast, 'broadcast')
        await app.async_refresh()
        connection.app = connection.app or app
    return connection.app


async def invoke(connection, invocation, timeout=-1, **place):
    return (await connection.async_ask('app.invoke', invocation=invocation, timeout=timeout if timeout >= 0 else None, **place))['result']


async def async_invoke_function(connection, invocation, timeout=-1):
    """Calls a function of openTerm2 or of a script: 'name(argument: "value")'."""
    return await invoke(connection, invocation, timeout)


def spell_call(name, **params):
    """A call with values that stay as they are, as far as they contain \\(...) too."""
    return f'{name}({", ".join(f"{key}: {json.dumps(value, ensure_ascii=False)}" for key, value in params.items() if value is not None)})'


class App:
    def __init__(self, connection):
        self.connection, self.windows, self.buried_sessions, self.broadcast_domains = connection, [], [], []
        self.app_active, self.current_window_id = True, None
        # The same thing keeps its object as long as a script holds on to it.
        self._things = weakref.WeakValueDictionary()

    async def async_refresh(self):
        self._update(await self.connection.async_ask('app.list'))

    def _thing(self, kind, name):
        found = self._things.get((kind, name))
        if not found:
            found = self._things[kind, name] = kind(self.connection, name, self)
        return found

    def _session(self, it):
        session = self._thing(Session, it['id'])
        session._update(it)
        return session

    def _node(self, it):
        return self._session(it['session']) if 'session' in it else Splitter(it['vertical'], [self._node(child) for child in it['children']])

    def _update(self, tree):
        windows = []
        for it in tree['windows']:
            window = self._thing(Window, it['id'])
            window.tabs, window.number, window.selected_tab_id = [], it['number'], it['active_tab']
            window.frame = it['frame'] and Frame(Point(it['frame']['x'], it['frame']['y']), Size(it['frame']['width'], it['frame']['height']))
            for about in it['tabs']:
                tab = self._thing(Tab, about['id'])
                tab.root, tab.active_session_id = self._node(about['root']), about['active_session']
                tab.minimized_sessions, tab.tab_group = [self._session(each) for each in about['minimized']], TabGroup.of(self.connection, about['group'])
                tab.tmux_window_id, tab.tmux_connection_id = about['tmux_window'], about['tmux_connection']
                window.tabs.append(tab)
            windows.append(window)
        self.windows, self.buried_sessions = windows, [self._session(it) for it in tree['buried']]
        self.app_active, self.current_window_id = tree['active']['app'], tree['active']['window']
        self._broadcast({'domains': tree['broadcast']})

    def _focus(self, it):
        if 'app' in it:
            self.app_active = it['app']
        elif 'window' in it and it['reason'] != 'resigned':
            self.current_window_id = it['window']
        elif 'tab' in it:
            window = self.get_window_for_tab(it['tab'])
            if window:
                window.selected_tab_id = it['tab']
        elif 'session' in it:
            _, tab = self.get_window_and_tab_for_session(self.get_session_by_id(it['session']))
            if tab:
                tab.active_session_id = it['session']

    def _broadcast(self, it):
        found = [[self.get_session_by_id(name) for name in domain] for domain in it['domains']]
        self.broadcast_domains = [BroadcastDomain([it for it in domain if it]) for domain in found]

    # ---- Finding things ----

    @property
    def terminal_windows(self):
        return self.windows

    @property
    def current_window(self):
        return self.get_window_by_id(self.current_window_id) or (self.windows[0] if self.windows else None)

    current_terminal_window = current_window

    def get_window_by_id(self, window_id):
        return next((it for it in self.windows if it.window_id == window_id), None)

    def get_tab_by_id(self, tab_id):
        return next((it for window in self.windows for it in window.tabs if it.tab_id == tab_id), None)

    def get_window_for_tab(self, tab_id):
        return next((window for window in self.windows for it in window.tabs if it.tab_id == tab_id), None)

    def get_session_by_id(self, session_id, include_buried=True):
        all_ = [it for window in self.windows for tab in window.tabs for it in tab.all_sessions] + (self.buried_sessions if include_buried else [])
        return next((it for it in all_ if it.session_id == session_id), None)

    def get_window_and_tab_for_session(self, session):
        for window in self.windows:
            for tab in window.tabs:
                if session and session.session_id in [it.session_id for it in tab.all_sessions]:
                    return window, tab
        return None, None

    # An older name for the same.
    get_tab_and_window_for_session = get_window_and_tab_for_session

    def pretty_str(self):
        return ''.join(it.pretty_str() for it in self.windows) + ('Buried sessions:\n' + ''.join(it.pretty_str('  ') for it in self.buried_sessions) if self.buried_sessions else '')

    # ---- Doing things ----

    async def async_activate(self, raise_all_windows=True, ignoring_other_apps=False):
        await self.connection.async_ask('app.activate', all_windows=raise_all_windows, force=ignoring_other_apps)

    async def async_get_variable(self, name):
        return (await self.connection.async_ask('app.get_variable', name=name))['value']

    async def async_set_variable(self, name, value):
        await self.connection.async_ask('app.set_variable', name=name, value=value)

    async def async_get_theme(self):
        return (await self.connection.async_ask('app.get_theme'))['theme']

    async def async_apply_layout(self, spec):
        await self.connection.async_ask('app.apply_layout', **spec)
        await self.async_refresh()

    async def async_move_session(self, session, destination, split_vertically, before):
        side = ('left' if before else 'right') if split_vertically else ('above' if before else 'below')
        await invoke(self.connection, spell_call('iterm2.move_session_beside', session=session.session_id, destination=destination.session_id, side=side))
        await self.async_refresh()
