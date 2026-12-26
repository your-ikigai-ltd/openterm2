"""Checks python/openterm2 against tests/fake_server.py, whose socket is in OPENTERM2_SOCKET. tests/utilities.sh runs it."""
import asyncio, pathlib, re, subprocess, sys

import iterm2
import iterm2.util
import openterm2

failed = 0


def check(what, got, wanted=True):
    global failed
    failed |= got != wanted
    print(f'ok   {what}' if got == wanted else f'FAIL {what}: wanted {wanted!r}, got {got!r}')


async def soon(do, wanted=True):
    """What a function gives, as soon as it is what it should be."""
    for _ in range(100):
        if do() == wanted:
            break
        await asyncio.sleep(0.01)
    return do()


async def fails(awaitable, kind):
    try:
        await awaitable
    except kind:
        return True


async def main(connection):
    event = lambda name, **params: connection.async_ask('fake.event', event=name, params=params)
    app = await iterm2.async_get_app(connection)
    check('one app', app is await iterm2.async_get_app(connection))
    window = app.current_terminal_window
    tab, session = window.current_tab, window.current_tab.current_session
    check('windows, tabs and sessions', (len(app.windows), len(window.tabs), len(tab.sessions), session.tab is tab, session.window is window), (1, 1, 1, True, True))

    # Text.
    await session.async_send_text('echo hello\n')
    contents = await session.async_get_screen_contents()
    check('screen', [contents.line(it).string for it in range(contents.number_of_lines)], ['$ echo hello', 'hello', '$'])
    check('a cell, and the cursor', (contents.line(1).string_at(1), contents.line(1).string_at(99), contents.cursor_coord), ('e', '', iterm2.Point(2, 2)))
    async with iterm2.Transaction(connection):
        info = await session.async_get_line_info()
        lines = await session.async_get_contents(info.overflow, 2)
    check('lines', ([it.string for it in lines], lines[0].hard_eol), (['$ echo hello', 'hello'], True))
    await session.async_inject(b'\x1b[2Jnew')
    check('inject', (await session.async_get_contents(0, 9))[0].string, 'new')

    # Panes, tabs and windows. The objects stay the same.
    other = await session.async_split_pane(vertical=True, before=True)
    check('split', (tab.root.vertical, tab.root.children, tab.current_session is other), (True, [other, session], True))
    below = await session.async_split_pane(profile='Second')
    check('split below', (tab.root.children[1].vertical, tab.root.children[1].sessions), (False, [session, below]))
    check('a wrong profile', await fails(session.async_split_pane(profile='None'), iterm2.SplitPaneException))
    check('as text', session.session_id in app.pretty_str())
    await tab.async_select_pane_in_direction(iterm2.NavigationDirection.LEFT)
    check('focus', await soon(lambda: tab.current_session is session))
    second = await window.async_create_tab(index=0, command='top')
    check('a new tab', (window.tabs[0] is second, window.current_tab is second), (True, True))
    await window.async_set_tabs([tab, second])
    check('its order', await soon(lambda: window.tabs == [tab, second]))
    await tab.async_activate()
    check('activate', await soon(lambda: window.current_tab is tab))
    new = await iterm2.Window.async_create(connection, profile='Second')
    check('a window', (len(app.windows), app.current_window is new), (2, True))
    await new.async_set_frame(iterm2.Frame(iterm2.Point(1, 2), iterm2.Size(300, 400)))
    check('its frame', await new.async_get_frame(), iterm2.Frame(iterm2.Point(1, 2), iterm2.Size(300, 400)))
    await new.async_set_fullscreen(True)
    check('fullscreen', await new.async_get_fullscreen())
    moved = await second.async_move_to_window()
    check('a tab to its own window', (moved.tabs, second.window is moved, window.tabs), ([second], True, [tab]))
    await app.async_move_session(below, session, True, True)
    check('move a session', tab.sessions, [other, below, session])
    third = await window.async_create_tab()
    group = await window.async_create_tab_group('work', [third], iterm2.Color(255, 0, 0))
    await group.async_set_name('play')
    await app.async_refresh()
    check('tab groups', (window.tab_groups[0].name, third.tab_group.color.red, await group.async_set_collapsed(True)), ('play', 255, True))
    await third.async_remove_from_tab_group()
    check('without a group', await soon(lambda: third.tab_group, None), None)
    await app.async_apply_layout({'tabs': [{'tab_id': tab.tab_id, 'root': {'vertical': False, 'children': [
        {'session_id': session.session_id}, {'session_id': other.session_id}, {'session_id': below.session_id}]}}]})
    check('layout', (tab.root.vertical, tab.sessions), (False, [session, other, below]))
    check('a wrong layout', await fails(app.async_apply_layout({'tabs': [{'tab_id': tab.tab_id, 'root': {'vertical': True, 'children': []}}]}), iterm2.RPCException))
    session.preferred_size = iterm2.Size(33, 7)
    await tab.async_update_layout()
    check('sizes', await soon(lambda: session.grid_size, iterm2.Size(33, 7)), iterm2.Size(33, 7))
    await below.async_set_buried(True)
    check('bury', await soon(lambda: app.buried_sessions, [below]), [below])
    await third.async_close(force=True)
    check('close', await soon(lambda: third in window.tabs, False), False)

    # Variables and functions.
    await session.async_set_variable('user.x', {'a': [1]})
    check('variables', (await session.async_get_variable('user.x'), await session.async_get_variable('user.none'), await tab.async_get_variable('id')), ({'a': [1]}, None, tab.tab_id))
    async with iterm2.VariableMonitor(connection, iterm2.VariableScopes.SESSION, 'user.x', session.session_id) as monitor:
        await session.async_set_variable('user.x', 'é')
        check('watch a variable', await monitor.async_get(), 'é')

    @iterm2.RPC
    async def shout(text, session_id=iterm2.Reference('id'), missing=iterm2.Reference('user.none?'), n=2):
        if text == 'bad':
            raise ValueError('too bad')
        return [text.upper() * n, session_id, missing]
    await shout.async_register(connection)
    check('a function', await session.async_invoke_function('shout(text: "a \\"b\\" (c, d)")'), ['A "B" (C, D)' * 2, session.session_id, None])
    check('its error', await fails(session.async_invoke_function('shout(text: "bad")'), iterm2.RPCException))
    check('no such function', await fails(iterm2.async_invoke_function(connection, 'nothing()'), iterm2.RPCException))
    check('alert', await iterm2.Alert('a "title"', 'with \\(this)').async_run(connection), 1000)
    check('ask for text', await iterm2.TextInputAlert('a', 'b', 'c', 'text \\ "x"').async_run(connection), 'text \\ "x"')
    poly = iterm2.PolyModalAlert('a', 'b')
    poly.add_button('Yes')
    poly.add_checkbox_item('one', 1)
    poly.add_combobox(['x', 'y'], 'y')
    poly.add_text_field('', 'text')
    result = await poly.async_run(connection)
    check('ask for more', (result.button, result.checks, result.combobox_text, result.text_field_text), ('Yes', ['one'], 'y', 'text'))

    # The status bar, titles and the menu.
    clicked = []

    @iterm2.StatusBarRPC
    async def show(knobs, size=iterm2.Reference('columns')):
        return [f'{size} {knobs["wide"]}']

    @iterm2.RPC
    async def click(session_id):
        clicked.append(session_id)
        await component.async_open_popover(session_id, '<b>', iterm2.util.Size(1, 2))
    component = iterm2.StatusBarComponent('Size', 'How wide it is', [iterm2.CheckboxKnob('Wide', True, 'wide'), iterm2.ColorKnob('Color', iterm2.Color(1, 2, 3), 'c')],
                                          '80', None, 'com.example.size', [iterm2.StatusBarComponent.Icon(1, 'x')])
    await component.async_register(connection, show, onclick=click)
    call = lambda name, **params: connection.async_ask('fake.call', name=name, params=params, session=session.session_id)
    check('a status bar component', (await call('show_com_example_size'))['result'], ['33 True'])
    await call('click_com_example_size', session_id=session.session_id)
    check('its click', clicked, [session.session_id])

    @iterm2.TitleProviderRPC
    async def title(name=iterm2.Reference('autoName?')):
        return name.upper()
    await title.async_register(connection, 'Loud', 'com.example.loud')
    check('a title', (await call('title'))['result'], 'DEFAULT')
    known = {it['name']: it for it in (await connection.async_ask('fake.functions'))['functions']}
    check('their roles', [known[it].get('role') for it in ('title', 'show_com_example_size', 'shout')], ['title', 'status_bar', None])

    # Profiles.
    change = iterm2.LocalWriteOnlyProfile()
    change.set_background_color(iterm2.Color(1, 2, 3))
    change.set_cursor_type(iterm2.CursorType.CURSOR_TYPE_VERTICAL)
    change.set_badge_text('hi')
    await session.async_set_profile_properties(change)
    profile = await session.async_get_profile()
    check('the profile of a session', (profile.background_color, profile.cursor_type, profile.badge_text, profile.name), (iterm2.Color(1, 2, 3), iterm2.CursorType.CURSOR_TYPE_VERTICAL, 'hi', 'Default'))
    await profile.async_set_blend(0.7)
    check('change it', (profile.blend, (await session.async_get_profile()).blend, (await iterm2.Profile.async_get_default(connection)).blend), (0.7, 0.7, 0.3))
    partial = [it for it in await iterm2.PartialProfile.async_query(connection) if it.name == 'Second'][0]
    full = await partial.async_get_full_profile()
    await full.async_set_color_preset(await iterm2.ColorPreset.async_get(connection, 'Light Background'))
    await full.async_make_default()
    check('presets', (await iterm2.ColorPreset.async_get_list(connection), (await iterm2.Profile.async_get_default(connection)).background_color.hex), (['Dark Background', 'Light Background'], '#ffffff'))
    check('no such preset', await iterm2.ColorPreset.async_get(connection, 'x'), None)
    await session.async_set_profile(full)
    check('another profile', (await session.async_get_profile()).name, 'Second')
    check('colours as in iTerm2', iterm2.Color.of(iterm2.Color(255, 0, 51, 102).get_dict()), iterm2.Color(255, 0, 51, 102))
    await iterm2.async_set_preference(connection, iterm2.PreferenceKey.DIM_ONLY_TEXT, True)
    check('preferences', await iterm2.async_get_preference(connection, 'DimOnlyText'))

    # Watching.
    async with iterm2.PromptMonitor(connection, session.session_id, list(iterm2.PromptMonitor.Mode)) as monitor:
        await session.async_send_text('seq 2\n')
        found = [await monitor.async_get(include_id=True) for _ in range(3)]
        mode = iterm2.PromptMonitor.Mode
        check('prompts', [(it[0], it[1]) for it in found[:2]], [(mode.COMMAND_START, 'seq 2'), (mode.COMMAND_END, 0)])
        prompt = await iterm2.async_get_prompt_by_id(connection, session.session_id, found[0][2])
        check('a prompt', (prompt.command, prompt.state, prompt.status, prompt.output_range.end.y - prompt.output_range.start.y), ('seq 2', iterm2.PromptState.FINISHED, 0, 2))
        check('the last prompt', (await iterm2.async_get_last_prompt(connection, session.session_id)).unique_id, found[2][2])
    async with session.get_screen_streamer() as streamer:
        await session.async_inject(b'\x1b[2Jchange')
        check('the screen', (await streamer.async_get()).line(0).string, 'change')
    selection = iterm2.Selection([iterm2.SubSelection(iterm2.WindowedCoordRange(iterm2.CoordRange(iterm2.Point(1, 0), iterm2.Point(3, 0))), iterm2.SelectionMode.CHARACTER, False)])
    await session.async_set_selection(selection)
    back = await session.async_get_selection()
    check('selection', (await session.async_get_selection_text(back), back.sub_selections[0].mode), ('ha', iterm2.SelectionMode.CHARACTER))
    async with iterm2.KeystrokeMonitor(connection, session.session_id) as monitor:
        pattern = iterm2.KeystrokePattern()
        pattern.required_modifiers, pattern.keycodes = [iterm2.Modifier.CONTROL], list(iterm2.Keycode)
        async with iterm2.KeystrokeFilter(connection, [pattern]):
            await event('keystroke', session=session.session_id, kind='down', characters='\x01', plain='a', keycode=0, modifiers=['control'])
            key = await monitor.async_get()
            check('keys', (key.keycode, key.modifiers, key.characters_ignoring_modifiers), (iterm2.Keycode.ANSI_A, [iterm2.Modifier.CONTROL], 'a'))
    check('key codes', (iterm2.Keycode.UP_ARROW.value, iterm2.Keycode.F20.value, iterm2.Keycode.ESCAPE.value, iterm2.Keycode.F1.value, iterm2.Keycode.HELP.value), (126, 90, 53, 122, 114))
    async with iterm2.CustomControlSequenceMonitor(connection, 'secret', r'^make-(\w+)$') as monitor:
        for name, text in (('wrong', 'make-a'), ('secret', 'other'), ('secret', 'make-b')):
            await event('custom', session=session.session_id, id=name, text=text)
        check('a sequence of its own', (await monitor.async_get())[1], 'b')
    async with iterm2.FocusMonitor(connection) as monitor:
        await tab.async_activate()
        check('watch the focus', (await monitor.async_get_next_update()).selected_tab_changed.tab_id, tab.tab_id)
        change = (await monitor.async_get_next_update()).window_changed
        check('and windows', (change.window_id, change.event), (window.window_id, iterm2.FocusUpdateWindowChanged.Reason.TERMINAL_WINDOW_BECAME_KEY))
    seen = []

    async def note(name):
        seen.append(name)
        try:
            await iterm2.async_wait_forever()
        except asyncio.CancelledError:
            seen.append(f'end {name}')
            raise
    task = await iterm2.EachSessionOnceMonitor.async_foreach_session_create_task(app, note)
    everyone = [it.session_id for each in app.windows for it in each.tabs[0].sessions] + [below.session_id]
    check('each session', sorted(await soon(lambda: sorted(seen), sorted(everyone))), sorted(everyone))
    async with iterm2.NewSessionMonitor(connection) as came, iterm2.SessionTerminationMonitor(connection) as went, iterm2.LayoutChangeMonitor(connection) as layout:
        added = await window.async_create_tab()
        name = added.current_session.session_id
        await layout.async_get()
        check('a session comes', await came.async_get(), name)
        check('and has its task', await soon(lambda: name in seen))
        await added.current_session.async_close()
        check('and goes', await went.async_get(), name)
        check('with its task', await soon(lambda: f'end {name}' in seen))
    task.cancel()

    # The rest.
    domain = iterm2.BroadcastDomain()
    domain.add_session(session)
    domain.add_session(other)
    await iterm2.async_set_broadcast_domains(connection, [domain])
    check('broadcast', await soon(lambda: [it.sessions for it in app.broadcast_domains], [[session, other]]), [[session, other]])
    await iterm2.Arrangement.async_save(connection, 'home')
    check('arrangements', await iterm2.Arrangement.async_list(connection), ['home'])
    check('no such arrangement', await fails(iterm2.Arrangement.async_restore(connection, 'x'), iterm2.SavedArrangementException))
    await iterm2.MainMenu.async_select_menu_item(connection, 'Zoom In on Selection')
    check('menu', ((await iterm2.MainMenu.async_get_menu_item_state(connection, 'Broadcast Input')).checked, await fails(iterm2.MainMenu.async_select_menu_item(connection, 'x'), iterm2.MenuItemException)), (True, True))
    tmux = (await iterm2.async_get_tmux_connections(connection))[0]
    made = await tmux.async_create_window()
    check('tmux', (await tmux.async_send_command('list-panes'), made.tabs[0].tmux_window_id, await made.tabs[0].current_session.async_run_tmux_command('x')), ('did list-panes', '@1', 'did x'))
    check('a mistake of tmux', await fails(tmux.async_send_command('bad'), iterm2.TmuxException))
    await session.async_set_session_note('text', visible=True)
    note = await session.async_get_session_note()
    check('note', (note.text, note.visible, note.collapsed), ('text', True, False))
    check('coprocess', (await session.async_run_coprocess('cat'), await session.async_run_coprocess('x'), await session.async_get_coprocess(), await session.async_stop_coprocess()), (True, False, 'cat', True))
    await iterm2.tool.async_register_web_view_tool(connection, 'Name', 'com.example.tool', False, 'http://localhost/')
    check('theme', await app.async_get_theme(), ['dark', 'automatic'])
    check('all at once', await asyncio.gather(*(session.async_get_variable('id') for _ in range(50))), [session.session_id] * 50)
    check('proxies', await fails(iterm2.Session.all_proxy(connection).async_send_text('x'), iterm2.InvalidSessionId))
    return 'result'


# The documentation is the contract, so nothing may be used that isn't in it.
root = pathlib.Path(__file__).parent.parent
METHOD = r'(?:[a-z_]+\.[a-z_]+|hello|subscribe|unsubscribe|register|unregister)'
text = (root / 'docs/api.md').read_text()
documented = set(re.findall(rf'`({METHOD})`', text[text.index('## Methods'):text.index('## Events')]))
used = set(re.findall(rf"(?:ask|_ask)\('({METHOD})'", ''.join(it.read_text() for it in [root / 'utilities/it2', *(root / 'python/openterm2').glob('*.py')])))
check('only methods that are documented', used - documented, set())
sys.path.insert(0, str(root / 'tests'))
import fake_server
check('all of them are in the fake server', {it for it in documented if not hasattr(fake_server.Model, 'do_' + it.replace('.', '_'))} - {'tab.title', 'status_bar.set_unread'}, set())

check('one package by two names', (iterm2.Session is openterm2.Session, iterm2.util is openterm2.util), (True, True))
check('what main gives', iterm2.run_until_complete(main), 'result')
quiet = subprocess.run([sys.executable, '-c', 'import iterm2\nasync def main(connection): pass\niterm2.run_until_complete(main)'],
                       env={**__import__('os').environ, 'OPENTERM2_SOCKET': '/nowhere', 'XDG_RUNTIME_DIR': '/nowhere'}, capture_output=True, text=True)
check('without openTerm2', (quiet.returncode, 'openTerm2 is not running' in quiet.stderr, 'Traceback' in quiet.stderr), (1, True, False))
sys.exit(failed)
