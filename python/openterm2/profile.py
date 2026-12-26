"""Profiles. PROPERTIES has all keys that scripts for iTerm2 use, and the classes get their properties and methods from it."""
import enum

from .color import Color
from .connection import RPCException


class BadGUIDException(RPCException):
    """There is no profile with this ID."""


class BackgroundImageMode(enum.Enum):
    STRETCH, TILE, ASPECT_FILL, ASPECT_FIT = 0, 1, 2, 3

    def toJSON(self):
        return str(self.value)


class CursorType(enum.Enum):
    CURSOR_TYPE_UNDERLINE, CURSOR_TYPE_VERTICAL, CURSOR_TYPE_BOX = 0, 1, 2


class ThinStrokes(enum.Enum):
    THIN_STROKES_SETTING_NEVER = 0
    THIN_STROKES_SETTING_RETINA_DARK_BACKGROUNDS_ONLY = 1
    THIN_STROKES_SETTING_DARK_BACKGROUNDS_ONLY = 2
    THIN_STROKES_SETTING_ALWAYS = 3
    THIN_STROKES_SETTING_RETINA_ONLY = 4


class UnicodeNormalization(enum.Enum):
    UNICODE_NORMALIZATION_NONE, UNICODE_NORMALIZATION_NFC, UNICODE_NORMALIZATION_NFD, UNICODE_NORMALIZATION_HFSPLUS = 0, 1, 2, 3


class CharacterEncoding(enum.Enum):
    CHARACTER_ENCODING_UTF_8 = 4


class OptionKeySends(enum.Enum):
    OPTION_KEY_NORMAL, OPTION_KEY_META, OPTION_KEY_ESC = 0, 1, 2


class InitialWorkingDirectory(enum.Enum):
    INITIAL_WORKING_DIRECTORY_CUSTOM = 'Yes'
    INITIAL_WORKING_DIRECTORY_HOME = 'No'
    INITIAL_WORKING_DIRECTORY_RECYCLE = 'Recycle'
    INITIAL_WORKING_DIRECTORY_ADVANCED = 'Advanced'


class IconMode(enum.Enum):
    NONE, AUTOMATIC, CUSTOM = 0, 1, 2


class TitleComponents(enum.Enum):
    SESSION_NAME, JOB, WORKING_DIRECTORY, TTY = 1, 2, 4, 8
    CUSTOM, PROFILE_NAME, PROFILE_AND_SESSION_NAME, USER, HOST, COMMAND_LINE, SIZE = 16, 32, 64, 128, 256, 512, 1024


def _same(names):
    """Properties whose key is their name with capital letters."""
    return {it: (it.replace('_', ' ').title(), None) for it in names.split()}


# The name of the property, its key in a profile, and the class of its values if they aren't plain ones.
PROPERTIES = {
    **_same('allow_title_reporting allow_title_setting ambiguous_double_width answerback_string application_keypad_allowed '
            'background_image_location badge_font badge_max_height badge_max_width badge_right_margin badge_text badge_top_margin '
            'blend blink_allowed blinking_cursor blur blur_radius close_sessions_on_end command cursor_boost custom_icon_path '
            'custom_window_title disable_printing disable_smcup_rmcup disable_window_resizing dynamic_profile_parent_name '
            'flashing_bell guid horizontal_spacing idle_code idle_period left_option_key_changeable minimum_contrast mouse_reporting '
            'name normal_font original_guid reduce_flicker right_option_key_changeable scrollback_lines scrollback_with_status_bar '
            'semantic_history send_bell_alert send_code_when_idle send_idle_alert send_new_output_alert send_session_ended_alert '
            'send_terminal_generated_alerts session_close_undo_timeout show_mark_indicators silence_bell smart_cursor_color '
            'smart_selection_rules sync_title transparency triggers triggers_use_interpolated_strings unicode_version '
            'unlimited_scrollback use_bold_font use_bright_bold use_cursor_guide use_custom_window_title use_italic_font use_tab_color '
            'use_underline_color vertical_spacing visual_bell'),
    'advanced_working_directory_pane_directory': ('AWDS Pane Directory', None),
    'advanced_working_directory_pane_setting': ('AWDS Pane Option', InitialWorkingDirectory),
    'advanced_working_directory_tab_directory': ('AWDS Tab Directory', None),
    'advanced_working_directory_tab_setting': ('AWDS Tab Option', InitialWorkingDirectory),
    'advanced_working_directory_window_directory': ('AWDS Window Directory', None),
    'advanced_working_directory_window_setting': ('AWDS Window Option', InitialWorkingDirectory),
    'ascii_anti_aliased': ('ASCII Anti Aliased', None),
    'ascii_ligatures': ('ASCII Ligatures', None),
    'automatic_profile_switching_rules': ('Bound Hosts', None),
    'background_image_mode': ('Background Image Mode', BackgroundImageMode),
    'bm_growl': ('BM Growl', None),
    'character_encoding': ('Character Encoding', CharacterEncoding),
    'cursor_type': ('Cursor Type', CursorType),
    'custom_directory': ('Working Directory', None),
    'dynamic_profile_file_name': ('Dynamic Profile Filename', None),
    'icon_mode': ('Icon', IconMode),
    'initial_directory_mode': ('Custom Directory', InitialWorkingDirectory),
    'key_mappings': ('Keyboard Map', None),
    'left_option_key_sends': ('Option Key Sends', OptionKeySends),
    'mouse_reporting_allow_mouse_wheel': ('Mouse Reporting allow mouse wheel', None),
    'non_ascii_anti_aliased': ('Non-ASCII Anti Aliased', None),
    'non_ascii_font': ('Non Ascii Font', None),
    'non_ascii_ligatures': ('Non-ASCII Ligatures', None),
    'only_the_default_bg_color_uses_transparency': ('Only The Default BG Color Uses Transparency', None),
    'place_prompt_at_first_column': ('Place Prompt at First Column', None),
    'prompt_before_closing': ('Prompt Before Closing 2', None),
    'right_option_key_sends': ('Right Option Key Sends', OptionKeySends),
    'scrollback_in_alternate_screen': ('Scrollback in Alternate Screen', None),
    'status_bar_enabled': ('Show Status Bar', None),
    'thin_strokes': ('Thin Strokes', ThinStrokes),
    'title_components': ('Title Components', None),
    'title_function': ('Title Function', None),
    'touchbar_mappings': ('Touch Bar Map', None),
    'unicode_normalization': ('Unicode Normalization', UnicodeNormalization),
    'use_built_in_powerline_glyphs': ('Draw Powerline Glyphs', None),
    'use_csi_u': ('Use libtickit protocol', None),
    'use_custom_command': ('Custom Command', None),
    'use_non_ascii_font': ('Use Non-ASCII Font', None),
    'use_separate_colors_for_light_and_dark_mode': ('Use Separate Colors for Light and Dark Mode', None),
    'use_transparency_initially': ('Initial Use Transparency', None),
}
for _name in [f'ansi_{it}_color' for it in range(16)] + [f'{it}_color' for it in (
        'background', 'badge', 'bold', 'cursor', 'cursor_guide', 'cursor_text', 'foreground', 'link', 'match_background', 'selected_text', 'selection', 'tab', 'underline')]:
    PROPERTIES[_name] = (_name.replace('_', ' ').title(), Color)
    for _mode in ('light', 'dark'):
        PROPERTIES[f'{_name}_{_mode}'] = (f'{PROPERTIES[_name][0]} ({_mode.title()})', Color)

READ_ONLY = ('guid', 'original_guid', 'dynamic_profile_file_name', 'dynamic_profile_parent_name')


def to_plain(value):
    if isinstance(value, Color):
        return value.hex if value.alpha == 255 and value.color_space.value == 'sRGB' else value.get_dict()
    if isinstance(value, enum.Enum):
        return value.value
    if isinstance(value, (list, tuple)):
        return [to_plain(it) for it in value]
    return value


def from_plain(value, kind):
    if value is None or kind is None:
        return value
    if kind is Color:
        return Color.of(value)
    try:
        return kind(value)
    except ValueError:
        return value


def _title_mask(value):
    """The parts of a title are one number."""
    return sum(it.value if isinstance(it, enum.Enum) else it for it in value) if isinstance(value, (list, tuple, set)) else value


class LocalWriteOnlyProfile:
    """Changes to a profile that go to a session: set_NAME(value) for every NAME in PROPERTIES."""

    def __init__(self, values=None):
        self.values = {key: to_plain(value) for key, value in (values or {}).items()}

    def set_title_function(self, display_name, identifier):
        self.values['Title Function'] = [display_name, identifier]

    def set_title_components(self, value):
        self.values['Title Components'] = _title_mask(value)


class WriteOnlyProfile:
    """Something with a profile that can be changed at once: async_set_NAME(value)."""

    def __init__(self, session_id, connection, guid=None):
        self.session_id, self.connection, self._guid = session_id, connection, guid

    async def async_set_properties(self, values):
        values = {key: to_plain(value) for key, value in values.items()}
        if self.session_id:
            await self.connection.async_ask('session.set_property', session=self.session_id, properties=values)
        else:
            await self.connection.async_ask('profile.set', profile=self._guid, properties=values)

    async def async_set_title_function(self, display_name, identifier):
        await self.async_set_properties({'Title Function': [display_name, identifier]})

    async def async_set_title_components(self, value):
        await self.async_set_properties({'Title Components': _title_mask(value)})

    async def async_set_color_preset(self, preset):
        """Takes over all colours of a preset, for light and dark mode as well."""
        values = {it.key: it for it in preset.values}
        for mode in ('Light', 'Dark'):
            values.update({f'{it.key} ({mode})': it for it in preset.values if not it.key.endswith(')')})
        await self.async_set_properties(values)


class Profile(WriteOnlyProfile):
    """A profile, or that of one session if it has a session_id. Its properties are those in PROPERTIES."""

    def __init__(self, session_id, connection, properties):
        super().__init__(session_id, connection, properties.get('Guid'))
        self._properties = dict(properties)

    async def async_set_properties(self, values):
        await super().async_set_properties(values)
        self._properties.update({key: to_plain(value) for key, value in values.items()})

    @property
    def all_properties(self):
        return dict(self._properties)

    @property
    def local_write_only_copy(self):
        return LocalWriteOnlyProfile(self._properties)

    @property
    def title_components(self):
        mask = self._properties.get('Title Components')
        return None if mask is None else [it for it in TitleComponents if mask & it.value]

    @property
    def title_function(self):
        value = self._properties.get('Title Function')
        return tuple(value) if value else None

    async def async_make_default(self):
        await self.connection.async_ask('profile.make_default', profile=self._guid)

    @staticmethod
    async def async_get(connection, guids=None):
        """All profiles, or those with these IDs."""
        try:
            found = (await connection.async_ask('profile.list', ids=guids))['profiles']
        except RPCException as problem:
            raise BadGUIDException(str(problem), problem.code) from problem
        return [Profile(None, connection, it['properties'] | {'Guid': it['id'], 'Name': it['name']}) for it in found]

    @staticmethod
    async def async_get_default(connection):
        found = (await connection.async_ask('profile.list', names=[]))['profiles']
        return (await Profile.async_get(connection, [it['id'] for it in found if it['is_default']]))[0]


class PartialProfile(Profile):
    """A profile with only some of its properties. The others are None."""

    @staticmethod
    async def async_query(connection, guids=None, properties=('Guid', 'Name')):
        found = (await connection.async_ask('profile.list', ids=guids, names=properties and list(properties)))['profiles']
        return [PartialProfile(None, connection, it['properties'] | {'Guid': it['id'], 'Name': it['name']}) for it in found]

    async def async_get_full_profile(self):
        if not self._guid:
            raise BadGUIDException('the profile has no ID')
        return (await Profile.async_get(self.connection, [self._guid]))[0]


def _add_property(name, key, kind):
    def get(self):
        return from_plain(self._properties.get(key), kind)

    def set_(self, value):
        self.values[key] = to_plain(value)

    async def async_set(self, value):
        await self.async_set_properties({key: value})

    if name not in Profile.__dict__:
        setattr(Profile, name, property(get, doc=f'The key "{key}".'))
    if name not in READ_ONLY:
        for cls, do, method in ((LocalWriteOnlyProfile, set_, f'set_{name}'), (WriteOnlyProfile, async_set, f'async_set_{name}')):
            if method not in cls.__dict__:
                do.__name__ = method
                setattr(cls, method, do)


for _name, (_key, _kind) in PROPERTIES.items():
    _add_property(_name, _key, _kind)
