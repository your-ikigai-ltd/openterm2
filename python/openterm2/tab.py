"""Tabs."""
import enum

from .session import Splitter


class NavigationDirection(enum.Enum):
    LEFT, RIGHT, ABOVE, BELOW = 'left', 'right', 'above', 'below'


class Tab:
    def __init__(self, connection, tab_id, app):
        self.connection, self.tab_id, self._app = connection, tab_id, app
        self.root, self.minimized_sessions, self.tab_group = Splitter(), [], None
        self.active_session_id = self.tmux_window_id = self.tmux_connection_id = None

    def __repr__(self):
        return f'<Tab id={self.tab_id} sessions={self.sessions}>'

    def pretty_str(self, indent=''):
        return f'{indent}Tab id={self.tab_id}\n{self.root.pretty_str(indent + "  ")}'

    @property
    def sessions(self):
        return self.root.sessions

    @property
    def all_sessions(self):
        return self.sessions + self.minimized_sessions

    @property
    def current_session(self):
        return next((it for it in self.sessions if it.session_id == self.active_session_id), None)

    @property
    def window(self):
        return self._app.get_window_for_tab(self.tab_id)

    async def _ask(self, method, **params):
        return await self.connection.async_ask(f'tab.{method}', tab=self.tab_id, **params)

    async def async_activate(self, order_window_front=True):
        await self._ask('activate', front=order_window_front)

    async_select = async_activate

    async def async_close(self, force=False):
        await self._ask('close', force=force)

    async def async_set_title(self, title):
        await self._ask('set_title', title=title)

    async def async_select_pane_in_direction(self, direction):
        return (await self._ask('select_pane', direction=direction.value))['session']

    async def async_update_layout(self):
        """Gives the sessions their preferred_size, as far as that goes."""
        await self._ask('set_sizes', sizes={it.session_id: {'columns': it.preferred_size.width, 'rows': it.preferred_size.height} for it in self.sessions})

    async def async_move_to_window(self):
        made = await self._ask('to_window')
        await self._app.async_refresh()
        return self._app.get_window_by_id(made['window'])

    async def async_get_variable(self, name):
        return (await self._ask('get_variable', name=name))['value']

    async def async_set_variable(self, name, value):
        await self._ask('set_variable', name=name, value=value)

    async def async_invoke_function(self, invocation, timeout=-1):
        from .app import invoke
        return await invoke(self.connection, invocation, timeout, tab=self.tab_id)

    async def async_add_to_tab_group(self, group):
        await self.connection.async_ask('tab_group.add', group=group.group_id, tab=self.tab_id)

    async def async_remove_from_tab_group(self):
        await self.connection.async_ask('tab_group.remove', tab=self.tab_id)
