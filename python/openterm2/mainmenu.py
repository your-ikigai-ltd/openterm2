"""The menu."""
from .connection import RPCException


class MenuItemException(RPCException):
    """An item could not be chosen."""


class MenuItemState:
    def __init__(self, checked, enabled):
        self.checked, self.enabled = checked, enabled


class MainMenu:
    @staticmethod
    async def _ask(connection, method, identifier):
        try:
            return await connection.async_ask(f'menu.{method}', item=getattr(identifier, 'value', identifier))
        except RPCException as problem:
            raise MenuItemException(str(problem), problem.code) from problem

    @staticmethod
    async def async_select_menu_item(connection, identifier):
        """An item by its path, such as "Shell/New Tab", or by its last part."""
        await MainMenu._ask(connection, 'select', identifier)

    @staticmethod
    async def async_get_menu_item_state(connection, identifier):
        return MenuItemState(**await MainMenu._ask(connection, 'state', identifier))
