"""What is in a terminal."""
from .connection import Monitor
from .util import Point


class LineContents:
    def __init__(self, it):
        self.string, self._cells, self._is_wrapped = it['text'], it.get('cells'), it['wrapped']

    @property
    def hard_eol(self):
        """Whether the line ends here, and doesn't go on in the next one."""
        return not self._is_wrapped

    def string_at(self, x):
        cells = self.string if self._cells is None else self._cells
        return cells[x] if 0 <= x < len(cells) else ''


class ScreenContents:
    """The lines on the screen, without those that have scrolled away."""

    def __init__(self, it):
        self._lines = [LineContents(line) for line in it['lines']]
        # As in iTerm2, y counts from the first line that is still there.
        self.cursor_coord = Point(it['cursor']['x'], it['cursor']['y'] - it['overflow'])
        self.number_of_lines_above_screen = it['first']

    @property
    def number_of_lines(self):
        return len(self._lines)

    def line(self, index):
        return self._lines[index]


class ScreenStreamer(Monitor):
    """Waits until the screen of a session changes. Session.get_screen_streamer makes one."""

    def __init__(self, connection, session_id, want_contents=True):
        super().__init__(connection, 'screen', session=session_id)
        self._session, self._wants = session_id, want_contents

    async def async_get(self, style=False):
        session = (await self._async_next())['session']
        # One look is enough for all changes until now.
        while not self._queue.empty():
            session = self._queue.get_nowait()['session']
        if self._wants:
            return ScreenContents(await self.connection.async_ask('session.read', session=session, cells=True))
