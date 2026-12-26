"""Groups of tabs, with a name and a colour."""
from .color import Color


class TabGroup:
    def __init__(self, connection, group_id, name, color, collapsed):
        self.connection, self.group_id, self.name, self.color, self.collapsed = connection, group_id, name, color, collapsed

    @staticmethod
    def of(connection, it):
        return TabGroup(connection, it['id'], it['name'], Color.of(it['color']), it['collapsed']) if it else None

    async def async_set_name(self, name):
        await self.connection.async_ask('tab_group.set_name', group=self.group_id, name=name)

    async def async_set_color(self, color):
        await self.connection.async_ask('tab_group.set_color', group=self.group_id, color=color.hex)

    async def async_set_collapsed(self, collapsed):
        """Gives how it is now, since a group with all tabs of a window stays open."""
        return (await self.connection.async_ask('tab_group.set_collapsed', group=self.group_id, collapsed=collapsed))['collapsed']
