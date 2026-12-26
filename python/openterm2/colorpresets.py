"""Collections of colours by a name."""
from .color import Color, ColorSpace
from .connection import RPCException


class ListPresetsException(RPCException):
    """The presets could not be listed."""


class GetPresetException(RPCException):
    """A preset could not be read."""


class ColorPreset:
    class Color(Color):
        """A colour, and the key of a profile that it is for, such as "Background Color"."""
        def __init__(self, r, g, b, a, color_space, key):
            super().__init__(r, g, b, a, color_space)
            self.key = key

    def __init__(self, name, colors):
        self.name, self.values = name, []
        for key, it in colors.items():
            it = Color.of(it)
            self.values.append(ColorPreset.Color(it.red, it.green, it.blue, it.alpha, it.color_space, key))

    def get_color_with_key(self, key):
        return next((it for it in self.values if it.key == key), None)

    @staticmethod
    async def async_get_list(connection):
        try:
            return (await connection.async_ask('color_preset.list'))['presets']
        except RPCException as problem:
            raise ListPresetsException(str(problem), problem.code) from problem

    @staticmethod
    async def async_get(connection, name):
        try:
            it = await connection.async_ask('color_preset.get', name=name)
        except RPCException as problem:
            if problem.code == 'not_found':
                return None
            raise GetPresetException(str(problem), problem.code) from problem
        return ColorPreset(it['name'], it['colors'])
