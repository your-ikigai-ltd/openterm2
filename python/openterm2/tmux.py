"""tmux -CC."""
from .app import async_get_app
from .connection import RPCException


class TmuxException(RPCException):
    """tmux could not do something."""


class TmuxConnection:
    def __init__(self, connection, connection_id, owning_session):
        self.connection, self.connection_id, self.owning_session = connection, connection_id, owning_session

    async def _ask(self, method, **params):
        try:
            return await self.connection.async_ask(f'tmux.{method}', connection=self.connection_id, **params)
        except RPCException as problem:
            raise TmuxException(str(problem), problem.code) from problem

    async def async_send_command(self, command):
        return (await self._ask('send', command=command))['output']

    async def async_set_tmux_window_visible(self, tmux_window_id, visible):
        await self._ask('set_window_visible', tmux_window=tmux_window_id, visible=visible)

    async def async_create_window(self):
        made = await self._ask('create_window')
        app = await async_get_app(self.connection)
        await app.async_refresh()
        return app.get_window_by_id(made['window'])


async def async_get_tmux_connections(connection):
    app = await async_get_app(connection)
    found = (await connection.async_ask('tmux.list'))['connections']
    return [TmuxConnection(connection, it['id'], app.get_session_by_id(it['session'])) for it in found]


async def async_get_tmux_connection_by_connection_id(connection, connection_id):
    return next((it for it in await async_get_tmux_connections(connection) if it.connection_id == connection_id), None)
