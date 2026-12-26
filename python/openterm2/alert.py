"""Questions to the user."""
from .app import invoke, spell_call


class Alert:
    """A question with buttons. Without one it has OK."""

    def __init__(self, title, subtitle, window_id=None):
        self.title, self.subtitle, self.window_id, self.buttons = title, subtitle, window_id, []

    def add_button(self, title):
        self.buttons.append(title)

    async def async_run(self, connection):
        """1000 for the first button, 1001 for the second, and so on."""
        return await invoke(connection, spell_call('iterm2.alert', title=self.title, subtitle=self.subtitle, buttons=self.buttons, window_id=self.window_id))


class TextInputAlert:
    """A question with a field for text."""

    def __init__(self, title, subtitle, placeholder, default_value, window_id=None):
        self.title, self.subtitle, self.placeholder, self.default_value, self.window_id = title, subtitle, placeholder, default_value, window_id

    async def async_run(self, connection):
        """The text, or None after Cancel."""
        return await invoke(connection, spell_call('iterm2.get_string', title=self.title, subtitle=self.subtitle, placeholder=self.placeholder,
                                                   defaultValue=self.default_value, window_id=self.window_id))


class PolyModalResult:
    """What was chosen in a PolyModalAlert. What it didn't ask for is None."""

    def __init__(self, button=None, tf_text=None, combo=None, checks=None):
        self.button, self.text_field_text, self.combobox_text, self.checks = button, tf_text, combo, checks
        self.tf_text, self.combo = tf_text, combo


class PolyModalAlert(Alert):
    """A question with buttons, checkboxes, a list and a text field."""

    def __init__(self, title, subtitle, window_id=None):
        super().__init__(title, subtitle, window_id)
        self.checkboxes, self.checkbox_defaults, self.combobox_items, self.combobox_default, self.text_field, self.width = [], [], [], '', [], 300

    def add_checkbox_item(self, item_text, item_default=0):
        self.checkboxes.append(item_text)
        self.checkbox_defaults.append(int(item_default))

    def add_checkboxes(self, items, defaults):
        assert len(items) == len(defaults), 'each checkbox needs a default value'
        for item, default in zip(items, defaults):
            self.add_checkbox_item(item, default)

    def add_combobox_item(self, item_text, is_default=False):
        self.combobox_items.append(item_text)
        if is_default:
            self.combobox_default = item_text

    def add_combobox(self, items, default=None):
        assert not default or default in items, 'the default value is not in the list'
        self.combobox_items += items
        self.combobox_default = default or self.combobox_default

    def add_text_field(self, placeholder, default):
        self.text_field = [placeholder, default]

    async def async_run(self, connection):
        found = await invoke(connection, spell_call(
            'iterm2.get_poly_modal_alert', title=self.title, subtitle=self.subtitle, buttons=self.buttons, checkboxes=self.checkboxes,
            checkboxDefaults=self.checkbox_defaults, comboboxItems=self.combobox_items, comboboxDefault=self.combobox_default,
            textFieldParams=self.text_field, width=self.width, window_id=self.window_id))
        return PolyModalResult(**{key: found.get(key) for key in ('button', 'tf_text', 'combo', 'checks')})
