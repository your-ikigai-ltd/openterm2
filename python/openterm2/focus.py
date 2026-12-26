"""What has the keyboard."""
import enum

from .connection import Monitor


class FocusUpdateApplicationActive:
    def __init__(self, active):
        self.application_active = active


class FocusUpdateWindowChanged:
    class Reason(enum.Enum):
        TERMINAL_WINDOW_BECAME_KEY, TERMINAL_WINDOW_IS_CURRENT, TERMINAL_WINDOW_RESIGNED_KEY = 0, 1, 2

    def __init__(self, window_id, event):
        self.window_id, self.event = window_id, event


class FocusUpdateSelectedTabChanged:
    def __init__(self, tab_id):
        self.tab_id = tab_id


class FocusUpdateActiveSessionChanged:
    def __init__(self, session_id):
        self.session_id = session_id


class FocusUpdate:
    """One change. The three others are None."""

    def __init__(self, application_active=None, window_changed=None, selected_tab_changed=None, active_session_changed=None):
        self.application_active, self.window_changed = application_active, window_changed
        self.selected_tab_changed, self.active_session_changed = selected_tab_changed, active_session_changed


class FocusMonitor(Monitor):
    def __init__(self, connection):
        super().__init__(connection, 'focus')

    async def async_get_next_update(self):
        it = await self._async_next()
        if 'app' in it:
            return FocusUpdate(application_active=FocusUpdateApplicationActive(it['app']))
        if 'window' in it:
            reason = {'key': 0, 'current': 1, 'resigned': 2}[it['reason']]
            return FocusUpdate(window_changed=FocusUpdateWindowChanged(it['window'], FocusUpdateWindowChanged.Reason(reason)))
        if 'tab' in it:
            return FocusUpdate(selected_tab_changed=FocusUpdateSelectedTabChanged(it['tab']))
        return FocusUpdate(active_session_changed=FocusUpdateActiveSessionChanged(it['session']))
