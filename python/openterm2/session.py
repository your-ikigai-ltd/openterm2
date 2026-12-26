"""Sessions, which are the terminals in the panes of a tab."""
import base64

from .connection import RPCException
from .profile import Profile
from .screen import LineContents, ScreenContents, ScreenStreamer
from .selection import Selection, SubSelection
from .util import Point, Size, size_str


class InvalidSessionId(RPCException):
    """This does not work with all sessions, or with the active one."""


class SplitPaneException(RPCException):
    """A pane could not be split."""


class SessionLineInfo:
    def __init__(self, it):
        self.mutable_area_height, self.scrollback_buffer_height = it['rows'], it['scrollback']
        self.overflow, self.first_visible_line_number = it['overflow'], it['first_visible']


class SessionNote:
    def __init__(self, text, visible, collapsed):
        self.text, self.visible, self.collapsed = text, visible, collapsed


class Splitter:
    """Panes, and other splitters, with lines of one direction between them."""

    def __init__(self, vertical=False, children=()):
        self.vertical, self.children = vertical, list(children)

    @property
    def sessions(self):
        return [it for child in self.children for it in ([child] if isinstance(child, Session) else child.sessions)]

    def pretty_str(self, indent=''):
        text = f'{indent}Splitter {"|" if self.vertical else "-"}\n'
        return text + ''.join(it.pretty_str(indent + '  ') for it in self.children)


class Session:
    def __init__(self, connection, session_id, app=None):
        self.connection, self.session_id, self._app = connection, session_id, app
        self.name, self.buried, self.grid_size, self.preferred_size = '', False, Size(0, 0), Size(0, 0)

    def __repr__(self):
        return f'<Session name={self.name} id={self.session_id}>'

    def pretty_str(self, indent=''):
        return f'{indent}Session "{self.name}" id={self.session_id} {size_str(self.grid_size)}\n'

    def _update(self, it):
        self.name, self.buried = it['name'], it['buried']
        size = Size(it['columns'], it['rows'])
        if size != self.grid_size:
            self.grid_size, self.preferred_size = size, Size(it['columns'], it['rows'])

    @staticmethod
    def active_proxy(connection):
        """For monitors of whatever session is active at the time."""
        return Session(connection, 'active')

    @staticmethod
    def all_proxy(connection):
        """For monitors of all sessions, also those to come."""
        return Session(connection, 'all')

    @property
    def tab(self):
        return self._app and self._app.get_window_and_tab_for_session(self)[1]

    @property
    def window(self):
        return self._app and self._app.get_window_and_tab_for_session(self)[0]

    async def _ask(self, method, **params):
        if self.session_id == 'all':
            raise InvalidSessionId(f'{method} needs one session, and not all')
        return await self.connection.async_ask(f'session.{method}', session=self.session_id, **params)

    # ---- What it shows ----

    async def async_get_screen_contents(self):
        return ScreenContents(await self._ask('read', cells=True))

    async def async_get_contents(self, first_line, number_of_lines):
        return [LineContents(it) for it in (await self._ask('read', first=first_line, count=number_of_lines, cells=True))['lines']]

    async def async_get_line_info(self):
        return SessionLineInfo(await self._ask('line_info'))

    def get_screen_streamer(self, want_contents=True):
        return ScreenStreamer(self.connection, self.session_id, want_contents)

    async def async_get_selection(self):
        found = await self.connection.async_ask('selection.get', session=self.session_id)
        return Selection([SubSelection.of(it) for it in found['selections']])

    async def async_get_selection_text(self, selection):
        return await selection.async_get_string(self.connection, self.session_id)

    async def async_set_selection(self, selection):
        await self.connection.async_ask('selection.set', session=self.session_id, selections=[it.dict for it in selection.sub_selections])

    async def async_add_annotation(self, range, text):
        await self._ask('annotate', range={'start': range.start.dict, 'end': range.end.dict}, text=text)

    # ---- What it gets ----

    async def async_send_text(self, text, suppress_broadcast=False):
        await self._ask('send_text', text=text, broadcast=not suppress_broadcast)

    async def async_inject(self, data):
        """Bytes that come as if a program had printed them."""
        await self._ask('inject', data=base64.b64encode(data).decode())

    async def async_activate(self, select_tab=True, order_window_front=True):
        await self._ask('activate', select_tab=select_tab, front=order_window_front)

    async def async_split_pane(self, vertical=False, before=False, profile=None, profile_customizations=None):
        """Gives the new session."""
        values = profile_customizations.values if profile_customizations else None
        try:
            made = await self._ask('split', vertical=vertical, before=before, profile=profile, properties=values)
        except RPCException as problem:
            raise SplitPaneException(str(problem), problem.code) from problem
        from .app import async_get_app
        app = await async_get_app(self.connection)
        await app.async_refresh()
        return app.get_session_by_id(made['session'])

    async def async_close(self, force=False):
        await self._ask('close', force=force)

    async def async_restart(self, only_if_exited=False):
        await self._ask('restart', only_if_ended=only_if_exited)

    async def async_set_buried(self, buried):
        await self._ask('bury', buried=buried)

    async def async_set_grid_size(self, size):
        await self._ask('resize', columns=size.width, rows=size.height)

    async def async_set_name(self, name):
        await self._ask('set_name', name=name)

    # ---- Its profile and variables ----

    async def async_get_profile(self):
        it = await self._ask('get_profile')
        return Profile(self.session_id, self.connection, it['properties'] | {'Guid': it['id'], 'Name': it['properties'].get('Name', it['name'])})

    async def async_set_profile(self, profile):
        """One that openTerm2 has, with the changes that this one may have."""
        await self._ask('set_profile', profile=profile.guid)
        if profile.session_id:
            await self._ask('set_property', properties=profile.all_properties)

    async def async_set_profile_properties(self, write_only_profile):
        await self._ask('set_property', properties=write_only_profile.values)

    async def async_get_variable(self, name):
        return (await self._ask('get_variable', name=name))['value']

    async def async_set_variable(self, name, value):
        await self._ask('set_variable', name=name, value=value)

    async def async_invoke_function(self, invocation, timeout=-1):
        from .app import invoke
        return await invoke(self.connection, invocation, timeout, session=self.session_id)

    async def async_get_session_note(self):
        return SessionNote(**await self._ask('get_note'))

    async def async_set_session_note(self, text=None, visible=None, collapsed=None):
        if text is None and visible is None and collapsed is None:
            raise ValueError('nothing to set')
        await self._ask('set_note', text=text, visible=visible, collapsed=collapsed)

    # ---- Coprocesses and tmux ----

    async def async_get_coprocess(self):
        return (await self._ask('get_coprocess'))['command']

    async def async_run_coprocess(self, command_line):
        return (await self._ask('run_coprocess', command=command_line))['started']

    async def async_stop_coprocess(self):
        return (await self._ask('stop_coprocess'))['stopped']

    async def async_run_tmux_command(self, command, timeout=-1):
        tab = self.tab
        if not tab or not tab.tmux_connection_id:
            raise RPCException('this is no session of tmux -CC', 'invalid')
        return (await self.connection.async_ask('tmux.send', connection=tab.tmux_connection_id, command=command, timeout=timeout if timeout >= 0 else None))['output']
