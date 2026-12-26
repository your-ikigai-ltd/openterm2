"""Windows."""
from .arrangement import SavedArrangementException, ask as ask_arrangement
from .connection import RPCException
from .tabgroup import TabGroup
from .util import Frame, Point, Size, frame_str


class CreateWindowException(RPCException):
    """A window could not be opened."""


class CreateTabException(RPCException):
    """A tab could not be opened."""


class SetPropertyException(RPCException):
    """Something about a window could not be changed."""


class GetPropertyException(RPCException):
    """Something about a window could not be read."""


class Window:
    def __init__(self, connection, window_id, app):
        self.connection, self.window_id, self._app = connection, window_id, app
        self.tabs, self.frame, self.number, self.selected_tab_id = [], None, 0, None

    def __repr__(self):
        return f'<Window id={self.window_id} tabs={self.tabs}>'

    def pretty_str(self, indent=''):
        return f'{indent}Window id={self.window_id} frame={frame_str(self.frame)}\n' + ''.join(it.pretty_str(indent + '  ') for it in self.tabs)

    @staticmethod
    async def async_create(connection, profile=None, command=None, profile_customizations=None):
        """Gives the new window, or None if its session has ended at once."""
        if command is not None and profile_customizations is not None:
            raise ValueError('command and profile_customizations do not go together')
        from .app import async_get_app
        values = profile_customizations.values if profile_customizations else None
        try:
            made = await connection.async_ask('window.create', profile=profile, command=command, properties=values)
        except RPCException as problem:
            raise CreateWindowException(str(problem), problem.code) from problem
        app = await async_get_app(connection)
        await app.async_refresh()
        return app.get_window_by_id(made['window'])

    @property
    def current_tab(self):
        return next((it for it in self.tabs if it.tab_id == self.selected_tab_id), None)

    @property
    def tab_groups(self):
        return list({it.tab_group.group_id: it.tab_group for it in self.tabs if it.tab_group}.values())

    async def _ask(self, method, _wrapper=RPCException, **params):
        try:
            return await self.connection.async_ask(method if '.' in method else f'window.{method}', window=self.window_id, **params)
        except RPCException as problem:
            raise _wrapper(str(problem), problem.code) from problem

    async def _tab(self, made):
        await self._app.async_refresh()
        return self._app.get_tab_by_id(made['tab'])

    async def async_create_tab(self, profile=None, command=None, index=None, profile_customizations=None, select=True):
        """Gives the new tab, or None if its session has ended at once."""
        if command is not None and profile_customizations is not None:
            raise ValueError('command and profile_customizations do not go together')
        values = profile_customizations.values if profile_customizations else None
        return await self._tab(await self._ask('tab.create', CreateTabException, profile=profile, command=command, index=index, properties=values, select=select))

    async def async_create_tmux_tab(self, tmux_connection):
        return await self._tab(await self._ask('tmux.create_window', CreateTabException, connection=tmux_connection.connection_id))

    async def async_create_tab_group(self, name, tabs, color=None):
        made = await self._ask('tab_group.create', name=name, tabs=[it.tab_id for it in tabs], color=color and color.hex)
        return TabGroup.of(self.connection, made['group'])

    async def async_set_tabs(self, tabs):
        await self._ask('set_tabs', tabs=[it.tab_id for it in tabs])

    async def async_activate(self):
        await self._ask('activate')

    async def async_close(self, force=False):
        await self._ask('close', force=force)

    async def async_get_frame(self):
        it = await self._ask('get_frame', GetPropertyException)
        return Frame(Point(it['x'], it['y']), Size(it['width'], it['height']))

    async def async_set_frame(self, frame):
        await self._ask('set_frame', SetPropertyException, x=frame.origin.x, y=frame.origin.y, width=frame.size.width, height=frame.size.height)

    async def async_get_fullscreen(self):
        return (await self._ask('get_fullscreen', GetPropertyException))['fullscreen']

    async def async_set_fullscreen(self, fullscreen):
        await self._ask('set_fullscreen', SetPropertyException, fullscreen=fullscreen)

    async def async_set_title(self, title):
        await self._ask('set_title', title=title)

    async def async_get_variable(self, name):
        return (await self._ask('get_variable', name=name))['value']

    async def async_set_variable(self, name, value):
        await self._ask('set_variable', name=name, value=value)

    async def async_invoke_function(self, invocation, timeout=-1):
        from .app import invoke
        return await invoke(self.connection, invocation, timeout, window=self.window_id)

    async def async_save_window_as_arrangement(self, name):
        await ask_arrangement(self.connection, 'save', name=name, window=self.window_id)

    async def async_restore_window_arrangement(self, name):
        await ask_arrangement(self.connection, 'restore', name=name, window=self.window_id)
