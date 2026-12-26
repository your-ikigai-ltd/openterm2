"""Settings of the whole app."""
import enum

# The names that iTerm2 gives them. docs/api.md says which ones openTerm2 has. Its own names, like "copy_on_select", work as well.
PreferenceKey = enum.Enum('PreferenceKey', dict(
    ACTIONS='Actions', ADJUST_WINDOW_FOR_FONT_SIZE_CHANGE='AdjustWindowForFontSizeChange',
    APPS_MAY_ACCESS_PASTEBOARD='AllowClipboardAccess', AUTO_COMMAND_HISTORY='AutoCommandHistory',
    AUTO_HIDE_TMUX_CLIENT_SESSION='AutoHideTmuxClientSession', BRACKETED_PASTE_MODE='BracketedPasteMode', CONTROL_REMAPPING='Control',
    CONVERT_DOS_NEWLINES='ConvertDosNewlines', CONVERT_UNICODE_PUNCTUATION='ConvertUnicodePunctuation',
    COPY_TO_PASTEBOARD_ON_SELECTION='CopySelection', CUSTOM_FOLDER_TO_LOAD_PREFS_FROM='PrefsCustomFolder',
    DEFAULT_TOOLBELT_WIDTH='Default Toolbelt Width', DIM_BACKGROUND_WINDOWS='DimBackgroundWindows',
    DIM_INACTIVE_SPLIT_PANES='DimInactiveSplitPanes', DIM_ONLY_TEXT='DimOnlyText',
    DISABLE_FULLSCREEN_TRANSPARENCY='DisableFullscreenTransparency', DISABLE_METAL_WHEN_UNPLUGGED='disableMetalWhenUnplugged',
    DISABLE_TRANSPARENCY_FOR_KEY_WINDOW='DisableTransparencyForKeyWindow',
    DOUBLE_CLICK_PERFORMS_SMART_SELECTION='DoubleClickPerformsSmartSelection', DRAW_WINDOW_BORDER='UseBorder',
    EMULATE_US_KEYBOARD='UseVirtualKeyCodesForDetectingDigits', ENABLE_BONJOUR_DISCOVERY='EnableRendezvous',
    ENABLE_DIVISION_VIEW='EnableDivisionView', ENABLE_PROXY_ICON='EnableProxyIcon', ENABLE_SEMANTIC_HISTORY='CommandSelection',
    ENABLE_SMART_WINDOW_PLACEMENT='SmartPlacement', ESCAPE_SHELL_CHARS_WITH_BACKSLASH='EscapeShellCharsWithBackslash',
    FLASH_TAB_BAR_IN_FULLSCREEN='FlashTabBarInFullscreen', FOCUS_FOLLOWS_MOUSE='FocusFollowsMouse',
    HIDE_FROM_DOCK_AND_APP_SWITCHER='HideFromDockAndAppSwitcher', HIDE_MENU_BAR_IN_FULLSCREEN='HideMenuBarInFullscreen',
    HIDE_SCROLLBAR='HideScrollbar', HIDE_TAB_ACTIVITY_INDICATOR='HideActivityIndicator', HIDE_TAB_BAR_WHEN_ONLY_ONE_TAB='HideTab',
    HIDE_TAB_CLOSE_BUTTON='HideTabCloseButton', HIDE_TAB_NUMBER='HideTabNumber', HTML_TAB_TITLES='HTMLTabTitles',
    INCLUDE_TRAILING_NEWLINE_WHEN_COPYING='CopyLastNewline', INSTANT_REPLAY_MEMORY_MB='IRMemory', ITERM_VERSION='iTerm Version',
    LEFT_COMMAND_REMAPPING='LeftCommand', LEFT_OPTION_REMAPPING='LeftOption', LEFT_TAB_BAR_WIDTH='LeftTabBarWidth',
    LOAD_PREFS_FROM_CUSTOM_FOLDER='LoadPrefsFromCustomFolder', MAXIMIZE_THROUGHPUT='metalMaximizeThroughput',
    MAX_VERTICALLY='MaxVertically', METAL_MAXIMIZE_THROUGHPUT='metalMaximizeThroughput',
    NATIVE_FULL_SCREEN_WINDOWS='UseLionStyleFullscreen', NUMBER_OF_SPACES_PER_TAB='NumberOfSpacesPerTab',
    ONLY_WHEN_MORE_TABS='OnlyWhenMoreTabs', OPEN_DEFAULT_ARRANGEMENT_AT_START='OpenArrangementAtStartup',
    OPEN_PROFILES_WINDOW_AT_START='OpenBookmark', OPEN_TMUX_WINDOWS_IN='OpenTmuxWindowsIn',
    OPTION_CLICK_MOVES_CURSOR='OptionClickMovesCursor', PASS_ON_CONTROL_CLICK='PassOnControlClick',
    PASTE_SPECIAL_CHUNK_DELAY='PasteSpecialChunkDelay', PASTE_SPECIAL_CHUNK_SIZE='PasteSpecialChunkSize',
    PASTE_SPECIAL_REGEX='PasteSpecialRegex', PASTE_SPECIAL_SUBSTITUTION='PasteSpecialSubstitution',
    PASTE_SPECIAL_USE_REGEX_SUBSTITUTION='PasteSpecialUseRegexSubstitution',
    PASTE_TAB_TO_STRING_TAB_STOP_SIZE='PasteTabToStringTabStopSize', PER_PANE_BACKGROUND_IMAGE='PerPaneBackgroundImage',
    PER_PANE_STATUS_BAR='SeparateStatusBarsPerPane', PREFER_INTEGRATED_GPU='preferIntegratedGPU',
    PRESERVE_WINDOW_SIZE_WHEN_TAB_BAR_VISIBILITY_CHANGES='PreserveWindowSizeWhenTabBarVisibilityChanges', PROMPT_ON_QUIT='PromptOnQuit',
    QUIT_WHEN_ALL_WINDOWS_CLOSED='QuitWhenAllWindowsClosed', REMOVE_CONTROL_CODES='RemoveControlCodes',
    RESTORE_ONLY_HOTKEY_AT_START='OpenNoWindowsAtStartup', RIGHT_COMMAND_REMAPPING='RightCommand', RIGHT_OPTION_REMAPPING='RightOption',
    SAVE_PASTE_HISTORY='SavePasteHistory', SHOW_FULL_SCREEN_TAB_BAR='ShowFullScreenTabBar', SHOW_PANE_TITLES='ShowPaneTitles',
    SHOW_TAB_NEW_OUTPUT_INDICATOR='ShowNewOutputIndicator', SIZE_CHANGES_AFFECT_PROFILE='Size Changes Affect Profile',
    SOFTWARE_UPDATE_ENABLE_AUTOMATIC_CHECKS='SUEnableAutomaticChecks', SOFTWARE_UPDATE_ENABLE_TEST_RELEASES='CheckTestRelease',
    SPLIT_PANE_DIMMING_AMOUNT='SplitPaneDimmingAmount', STATUS_BAR_POSITION='StatusBarPosition',
    STRETCH_TABS_TO_FILL_BAR='StretchTabsToFillBar', SWITCH_PANE_MODIFIER='SwitchPaneModifier', SWITCH_TAB_MODIFIER='SwitchTabModifier',
    SWITCH_WINDOW_MODIFIER='SwitchWindowModifier', TAB_TRANSFORM='TabTransform', TAP_BAR_POSTIION='TabViewType',
    TEXT_SIZE_CHANGES_AFFECT_PROFILE='Size Changes Affect Profile', THEME='TabStyleWithAutomaticOption',
    THREE_FINGER_EMULATES='ThreeFingerEmulates', TMUX_DASHBOARD_LIMIT='TmuxDashboardLimit',
    TRIPLE_CLICK_SELECTS_FULL_WRAPPED_LINES='TripleClickSelectsFullWrappedLines', USE_METAL='UseMetal',
    USE_TMUX_PROFILE='TmuxUsesDedicatedProfile', WINDOW_NUMBER='WindowNumber', WORD_CHARACTERS='WordCharacters',
))


async def async_get_preference(connection, key):
    key = getattr(key, 'value', key)
    return (await connection.async_ask('preferences.get', keys=[key]))['values'].get(key)


async def async_set_preference(connection, key, value):
    """None is for the usual value."""
    await connection.async_ask('preferences.set', values={getattr(key, 'value', key): value})
