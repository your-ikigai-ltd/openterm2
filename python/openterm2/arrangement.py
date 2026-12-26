"""Windows that are saved by a name."""
from .connection import RPCException


class SavedArrangementException(RPCException):
    """An arrangement could not be saved or opened."""


async def ask(connection, method, **params):
    try:
        return await connection.async_ask(f'arrangement.{method}', **params)
    except RPCException as problem:
        raise SavedArrangementException(str(problem), problem.code) from problem


class Arrangement:
    @staticmethod
    async def async_save(connection, name):
        await ask(connection, 'save', name=name)

    @staticmethod
    async def async_restore(connection, name, window_id=None):
        """In new windows, or as tabs of the window with this ID."""
        await ask(connection, 'restore', name=name, window=window_id)

    @staticmethod
    async def async_list(connection):
        return (await ask(connection, 'list'))['arrangements']
