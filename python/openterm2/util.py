"""Sizes, places and ranges."""
import asyncio, json


class _Value:
    """Has the attributes in `_names`, and is equal to another one with the same."""
    _names = ()

    def __eq__(self, other):
        return type(self) is type(other) and all(getattr(self, it) == getattr(other, it) for it in self._names)

    def __hash__(self):
        return hash(tuple(getattr(self, it) for it in self._names))

    def __repr__(self):
        return f'{type(self).__name__}({", ".join(f"{it}={getattr(self, it)!r}" for it in self._names)})'

    @property
    def dict(self):
        return {it: getattr(self, it) for it in self._names}

    @property
    def json(self):
        return json.dumps(self.dict, default=lambda it: it.dict)


class Size(_Value):
    _names = ('width', 'height')

    def __init__(self, width, height):
        self.width, self.height = width, height


class Point(_Value):
    _names = ('x', 'y')

    def __init__(self, x, y):
        self.x, self.y = x, y


class Frame(_Value):
    """The place of a window. In openTerm2 y goes down from the top of the screen. On Wayland, x and y are None."""
    _names = ('origin', 'size')

    def __init__(self, origin=None, size=None):
        self.origin, self.size = origin or Point(0, 0), size or Size(0, 0)


class CoordRange(_Value):
    """From one cell to the first one after it that doesn't belong to the range."""
    _names = ('start', 'end')

    def __init__(self, start, end):
        self.start, self.end = start, end

    @staticmethod
    def of(it):
        return CoordRange(Point(**it['start']), Point(**it['end']))


class Range(_Value):
    _names = ('location', 'length')

    def __init__(self, location, length):
        self.location, self.length = location, length


class WindowedCoordRange(_Value):
    """Cells, and the only columns of them that count."""
    _names = ('coordRange', 'columnRange')

    def __init__(self, coordRange, columnRange=None):
        self.coordRange, self.columnRange = coordRange, columnRange or Range(0, 0)

    @property
    def has_window(self):
        return self.columnRange.length > 0

    @property
    def start(self):
        return Point(self.columnRange.location if self.has_window else self.coordRange.start.x, self.coordRange.start.y)

    @property
    def end(self):
        return Point(self.columnRange.location + self.columnRange.length if self.has_window else self.coordRange.end.x, self.coordRange.end.y)


def size_str(size):
    return f'({size.width}, {size.height})' if size else '[Undefined]'


def frame_str(frame):
    return f'[({frame.origin.x}, {frame.origin.y}) {size_str(frame.size)}]' if frame else '[Undefined]'


async def async_wait_forever():
    await asyncio.get_running_loop().create_future()
