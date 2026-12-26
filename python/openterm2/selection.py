"""Selected text."""
import enum

from .util import CoordRange, Range, WindowedCoordRange


class SelectionMode(enum.Enum):
    CHARACTER, WORD, LINE, SMART, BOX, WHOLE_LINE = range(6)

    @staticmethod
    def from_proto_value(value):
        return SelectionMode(value)

    @staticmethod
    def to_proto_value(value):
        return value.value


class SubSelection:
    """One piece of a selection."""

    def __init__(self, windowed_coord_range, mode, connected):
        self.windowed_coord_range, self.mode, self.connected = windowed_coord_range, mode, connected

    @property
    def windowedCoordRange(self):
        return self.windowed_coord_range

    @staticmethod
    def of(it):
        columns = it.get('columns')
        columns = Range(columns['first'], columns['count']) if columns else None
        return SubSelection(WindowedCoordRange(CoordRange.of(it['range']), columns), SelectionMode[it['mode'].upper()], it.get('connected', False))

    @property
    def dict(self):
        place = self.windowed_coord_range
        return {'range': {'start': place.coordRange.start.dict, 'end': place.coordRange.end.dict}, 'mode': self.mode.name.lower(), 'connected': self.connected,
                'columns': {'first': place.columnRange.location, 'count': place.columnRange.length} if place.has_window else None}

    async def async_get_string(self, connection, session_id):
        return await Selection([self]).async_get_string(connection, session_id)


class Selection:
    def __init__(self, sub_selections):
        self.sub_selections = list(sub_selections)

    @property
    def subSelections(self):
        return self.sub_selections

    async def async_get_string(self, connection, session_id, width=None):
        return (await connection.async_ask('selection.text', session=session_id, selections=[it.dict for it in self.sub_selections]))['text']
