"""Scripts for openTerm2. The names are those of iTerm2's Python API (https://iterm2.com/python-api/), and `import iterm2` works
too, so its scripts run here. It needs nothing but Python 3.8 or later.

    import openterm2

    async def main(connection):
        app = await openterm2.async_get_app(connection)
        await app.current_window.current_tab.current_session.async_send_text("echo hello\\n")

    openterm2.run_until_complete(main)"""
from . import (alert, app, arrangement, broadcast, capabilities, color, colorpresets, connection, customcontrol, focus, keyboard, lifecycle,
               mainmenu, preferences, profile, prompt, registration, rpc, screen, selection, session, statusbar, tab, tabgroup, tmux, tool,
               transaction, util, variables, window)
from .alert import Alert, PolyModalAlert, PolyModalResult, TextInputAlert
from .app import App, CreateWindowException, async_get_app, async_invoke_function
from .arrangement import Arrangement, SavedArrangementException
from .broadcast import BroadcastDomain, async_set_broadcast_domains
from .color import Color, ColorSpace
from .colorpresets import ColorPreset, GetPresetException, ListPresetsException
from .connection import Connection, DisconnectedException, RPCException, run_forever, run_until_complete
from .customcontrol import CustomControlSequenceMonitor
from .focus import (FocusMonitor, FocusUpdate, FocusUpdateActiveSessionChanged, FocusUpdateApplicationActive, FocusUpdateSelectedTabChanged,
                    FocusUpdateWindowChanged)
from .keyboard import Keycode, Keystroke, KeystrokeFilter, KeystrokeMonitor, KeystrokePattern, Modifier
from .lifecycle import EachSessionOnceMonitor, LayoutChangeMonitor, NewSessionMonitor, SessionTerminationMonitor
from .mainmenu import MainMenu, MenuItemException, MenuItemState
from .preferences import PreferenceKey, async_get_preference, async_set_preference
from .profile import (BackgroundImageMode, BadGUIDException, CharacterEncoding, CursorType, IconMode, InitialWorkingDirectory,
                      LocalWriteOnlyProfile, OptionKeySends, PartialProfile, Profile, ThinStrokes, TitleComponents, UnicodeNormalization,
                      WriteOnlyProfile)
from .prompt import Prompt, PromptMonitor, PromptState, async_get_last_prompt, async_get_prompt_by_id, async_list_prompts
from .registration import RPC, ContextMenuProviderRPC, Reference, StatusBarRPC, TitleProviderRPC
from .screen import LineContents, ScreenContents, ScreenStreamer
from .selection import Selection, SelectionMode, SubSelection
from .session import InvalidSessionId, Session, SessionLineInfo, SessionNote, SplitPaneException, Splitter
from .statusbar import CheckboxKnob, ColorKnob, Knob, PositiveFloatingPointKnob, StatusBarComponent, StringKnob
from .tab import NavigationDirection, Tab
from .tabgroup import TabGroup
from .tmux import TmuxConnection, TmuxException, async_get_tmux_connection_by_connection_id, async_get_tmux_connections
from .tool import async_register_web_view_tool
from .transaction import Transaction
from .util import CoordRange, Frame, Point, Range, Size, WindowedCoordRange, async_wait_forever, frame_str, size_str
from .variables import VariableMonitor, VariableScopes
from .window import CreateTabException, GetPropertyException, SetPropertyException, Window

__version__ = '0.1.0'
