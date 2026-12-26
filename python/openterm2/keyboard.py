"""Keys. The codes are those of a Mac's keyboard, as in iTerm2, and belong to places on the keyboard, not to letters."""
import enum

from .connection import Monitor


class Modifier(enum.Enum):
    CONTROL, OPTION, COMMAND, SHIFT, FUNCTION, NUMPAD = 1, 2, 3, 4, 5, 6

    @staticmethod
    def from_cocoa(value):
        return [it for it in Modifier if value & _BITS[it]]

    def to_cocoa(self):
        return _BITS[self]


_BITS = {Modifier.CONTROL: 1 << 18, Modifier.OPTION: 1 << 19, Modifier.COMMAND: 1 << 20, Modifier.SHIFT: 1 << 17, Modifier.FUNCTION: 1 << 23, Modifier.NUMPAD: 1 << 21}
# On Linux, Option is Alt and Command is Super.
_NAMES = {Modifier.CONTROL: 'control', Modifier.OPTION: 'alt', Modifier.COMMAND: 'super', Modifier.SHIFT: 'shift', Modifier.FUNCTION: 'function', Modifier.NUMPAD: 'numpad'}

# From 0 on, and a - where there is no key.
_KEYS = ('ANSI_A ANSI_S ANSI_D ANSI_F ANSI_H ANSI_G ANSI_Z ANSI_X ANSI_C ANSI_V - ANSI_B ANSI_Q ANSI_W ANSI_E ANSI_R ANSI_Y ANSI_T ANSI_1 ANSI_2 '
         'ANSI_3 ANSI_4 ANSI_6 ANSI_5 ANSI_EQUAL ANSI_9 ANSI_7 ANSI_MINUS ANSI_8 ANSI_0 ANSI_RIGHT_BRACKET ANSI_O ANSI_U ANSI_LEFT_BRACKET ANSI_I '
         'ANSI_P RETURN ANSI_L ANSI_J ANSI_QUOTE ANSI_K ANSI_SEMICOLON ANSI_BACKSLASH ANSI_COMMA ANSI_SLASH ANSI_N ANSI_M ANSI_PERIOD TAB SPACE '
         'ANSI_GRAVE DELETE - ESCAPE RIGHT_COMMAND COMMAND SHIFT CAPS_LOCK OPTION CONTROL RIGHT_SHIFT RIGHT_OPTION RIGHT_CONTROL FUNCTION F17 '
         'ANSI_KEYPAD_DECIMAL - ANSI_KEYPAD_MULTIPLY - ANSI_KEYPAD_PLUS - ANSI_KEYPAD_CLEAR VOLUME_UP VOLUME_DOWN MUTE ANSI_KEYPAD_DIVIDE '
         'ANSI_KEYPAD_ENTER - ANSI_KEYPAD_MINUS F18 F19 ANSI_KEYPAD_EQUALS ANSI_KEYPAD0 ANSI_KEYPAD1 ANSI_KEYPAD2 ANSI_KEYPAD3 ANSI_KEYPAD4 '
         'ANSI_KEYPAD5 ANSI_KEYPAD6 ANSI_KEYPAD7 F20 ANSI_KEYPAD8 ANSI_KEYPAD9 - - - F5 F6 F7 F3 F8 F9 - F11 - F13 F16 F14 - F10 - F12 - F15 '
         'HELP HOME PAGE_UP FORWARD_DELETE F4 END F2 PAGE_DOWN F1 LEFT_ARROW RIGHT_ARROW DOWN_ARROW UP_ARROW')
Keycode = enum.Enum('Keycode', {name: code for code, name in enumerate(_KEYS.split()) if name != '-'})


class Keystroke:
    class Action(enum.Enum):
        NA, KEY_DOWN, KEY_UP, FLAGS_CHANGED = range(4)

    def __init__(self, it):
        self.characters, self.characters_ignoring_modifiers = it['characters'], it['plain']
        self.keycode = Keycode(it['keycode']) if it['keycode'] in Keycode._value2member_map_ else it['keycode']
        self.modifiers = [key for key, name in _NAMES.items() if name in it['modifiers']]
        self.action = {'down': Keystroke.Action.KEY_DOWN, 'up': Keystroke.Action.KEY_UP, 'flags': Keystroke.Action.FLAGS_CHANGED}[it['kind']]
        self.session_id = it.get('session')

    def __repr__(self):
        return f'Keystroke(chars={self.characters!r}, charsIgnoringModifiers={self.characters_ignoring_modifiers!r}, modifiers={self.modifiers}, keyCode={self.keycode})'


class KeystrokePattern:
    """Which keys a KeystrokeFilter takes away."""

    def __init__(self):
        self.required_modifiers, self.forbidden_modifiers, self.keycodes, self.characters, self.characters_ignoring_modifiers = [], [], [], [], []

    @property
    def dict(self):
        return {'required': [_NAMES[it] for it in self.required_modifiers], 'forbidden': [_NAMES[it] for it in self.forbidden_modifiers],
                'keycodes': [getattr(it, 'value', it) for it in self.keycodes], 'characters': list(self.characters), 'plain': list(self.characters_ignoring_modifiers)}


class KeystrokeMonitor(Monitor):
    """Gets the keys that are pressed in a session, or in all of them."""

    def __init__(self, connection, session=None, advanced=False):
        super().__init__(connection, 'keystroke', session=session, advanced=advanced or None)

    async def async_get(self):
        return Keystroke(await self._async_next())


class KeystrokeFilter:
    """As long as this is open, openTerm2 and the program in the terminal don't get the keys that fit the patterns."""

    def __init__(self, connection, patterns, session=None):
        self.connection, self._patterns, self._session, self._filter = connection, patterns, session, None

    async def __aenter__(self):
        self._filter = (await self.connection.async_ask('keys.filter', patterns=[it.dict for it in self._patterns], session=self._session))['filter']
        return self

    async def __aexit__(self, *_):
        await self.connection.async_ask('keys.unfilter', filter=self._filter)
