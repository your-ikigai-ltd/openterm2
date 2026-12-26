"""Variables of sessions, tabs, windows and the app."""
import enum

from .connection import Monitor


class VariableScopes(enum.Enum):
    SESSION, TAB, WINDOW, APP = 1, 2, 3, 4


class VariableMonitor(Monitor):
    """Gets the new values of a variable. The identifier is an ID, "active" or "all", and None for the app."""

    def __init__(self, connection, scope, name, identifier):
        super().__init__(connection, 'variable', scope=scope.name.lower(), name=name, id=identifier)

    async def async_get(self):
        return (await self._async_next())['value']
