"""Parts of the status bar that a script fills."""
import enum, re

from .color import Color
from .registration import describe


class Knob:
    """Something that the user can set."""
    kind = ''

    def __init__(self, name, default_value, key, placeholder=''):
        self.name, self.default_value, self.key, self.placeholder = name, default_value, key, placeholder

    @property
    def dict(self):
        value = self.default_value.hex if isinstance(self.default_value, Color) else self.default_value
        return {'kind': self.kind, 'name': self.name, 'key': self.key, 'value': value, 'placeholder': self.placeholder}


class CheckboxKnob(Knob):
    kind = 'checkbox'


class StringKnob(Knob):
    kind = 'string'

    def __init__(self, name, placeholder, default_value, key):
        super().__init__(name, default_value, key, placeholder)


class PositiveFloatingPointKnob(Knob):
    kind = 'number'


class ColorKnob(Knob):
    kind = 'color'


class StatusBarComponent:
    class Icon:
        """A PNG in base64, of 16 by 17 points."""
        def __init__(self, scale, base64_data):
            self.scale, self.base64_data = scale, base64_data

    class Format(enum.Enum):
        PLAIN_TEXT, HTML = 'text', 'html'

    def __init__(self, short_description, detailed_description, knobs, exemplar, update_cadence, identifier, icons=(), format=Format.PLAIN_TEXT):
        self.short_description, self.detailed_description, self.knobs, self.exemplar = short_description, detailed_description, knobs, exemplar
        self.update_cadence, self.identifier, self.icons, self.format, self._connection = update_cadence, identifier, icons, format, None

    async def async_register(self, connection, coro, timeout=None, onclick=None):
        self._connection = connection
        # Several scripts may have a function with the same name.
        name = re.sub(r'\W', '_', self.identifier)
        component = {'description': self.short_description, 'details': self.detailed_description, 'exemplar': self.exemplar, 'cadence': self.update_cadence,
                     'knobs': [it.dict for it in self.knobs], 'icons': [{'scale': it.scale, 'data': it.base64_data} for it in self.icons], 'format': self.format.value}
        if onclick:
            await connection.async_register(f'click_{name}', onclick, timeout=timeout, **describe(onclick))
        await connection.async_register(f'show_{name}', coro, timeout=timeout, role='status_bar', title=self.short_description, id=self.identifier,
                                        component=component, on_click=f'click_{name}' if onclick else None, **describe(coro))

    async def async_open_popover(self, session_id, html, size):
        """Shows a page beside the component."""
        await self._connection.async_ask('status_bar.popover', id=self.identifier, session=session_id, html=html, width=size.width, height=size.height)

    async def async_set_unread_count(self, session_id, count):
        """The number on the component, in one session or in all of them if session_id is None."""
        await self._connection.async_ask('status_bar.set_unread', id=self.identifier, session=session_id, count=count)
