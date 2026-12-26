// Tests of the core's parts. tests/run.sh builds and runs them.
#![allow(dead_code, unused_imports)]
#[path = "../src/actions.rt"] mod actions;
#[path = "../src/app.rt"] mod app;
#[path = "../src/bar.rt"] mod bar;
#[path = "../src/bmp.rt"] mod bmp;
#[path = "../src/boards.rt"] mod boards;
#[path = "../src/chat.rt"] mod chat;
#[path = "../src/claude.rt"] mod claude;
#[path = "../src/config.rt"] mod config;
#[path = "../src/dbus.rt"] mod dbus;
#[path = "../src/deeds.rt"] mod deeds;
#[path = "../src/draw.rt"] mod draw;
#[path = "../src/dynamic.rt"] mod dynamic;
#[path = "../src/entry.rt"] mod entry;
#[path = "../src/errands.rt"] mod errands;
#[path = "../src/events.rt"] mod events;
#[path = "../src/expr.rt"] mod expr;
#[path = "../src/files.rt"] mod files;
#[path = "../src/font.rt"] mod font;
#[path = "../src/gif.rt"] mod gif;
#[path = "../src/glyphs.rt"] mod glyphs;
#[path = "../src/help.rt"] mod help;
#[path = "../src/history.rt"] mod history;
#[path = "../src/icons.rt"] mod icons;
#[path = "../src/image.rt"] mod image;
#[path = "../src/input.rt"] mod input;
#[path = "../src/jpeg.rt"] mod jpeg;
#[path = "../src/json.rt"] mod json;
#[path = "../src/keep.rt"] mod keep;
#[path = "../src/keys.rt"] mod keys;
#[path = "../src/kitty.rt"] mod kitty;
#[path = "../src/layout.rt"] mod layout;
#[path = "../src/markdown.rt"] mod markdown;
#[path = "../src/menu.rt"] mod menu;
#[path = "../src/menus.rt"] mod menus;
#[path = "../src/monitor.rt"] mod monitor;
#[path = "../src/notices.rt"] mod notices;
#[path = "../src/paint.rt"] mod paint;
#[path = "../src/panel.rt"] mod panel;
#[path = "../src/sheet.rt"] mod sheet;
#[path = "../src/frame.rt"] mod frame;
#[path = "../src/switch.rt"] mod switch;
#[path = "../src/more.rt"] mod more;
#[path = "../src/hotkey.rt"] mod hotkey;
#[path = "../src/web.rt"] mod web;
#[path = "../src/parser.rt"] mod parser;
#[path = "../src/passwords.rt"] mod passwords;
#[path = "../src/paste.rt"] mod paste;
#[path = "../src/presets.rt"] mod presets;
#[path = "../src/procs.rt"] mod procs;
#[path = "../src/pty.rt"] mod pty;
#[path = "../src/raster.rt"] mod raster;
#[path = "../src/regex.rt"] mod regex;
#[path = "../src/screen.rt"] mod screen;
#[path = "../src/scripts.rt"] mod scripts;
#[path = "../src/server.rt"] mod server;
#[path = "../src/session.rt"] mod session;
#[path = "../src/settings.rt"] mod settings;
#[path = "../src/shape.rt"] mod shape;
#[path = "../src/sixel.rt"] mod sixel;
#[path = "../src/start.rt"] mod start;
#[path = "../src/tabs.rt"] mod tabs;
#[path = "../src/theme.rt"] mod theme;
#[path = "../src/time.rt"] mod time;
#[path = "../src/tmux.rt"] mod tmux;
#[path = "../src/tools.rt"] mod tools;
#[path = "../src/trigger.rt"] mod trigger;
#[path = "../src/ui.rt"] mod ui;
#[path = "../src/vars.rt"] mod vars;
#[path = "../src/view.rt"] mod view;
#[path = "../src/webp.rt"] mod webp;
#[path = "../src/widths.rt"] mod widths;
#[path = "../src/workgroup.rt"] mod workgroup;

use layout::{Area, Node};
use screen::*;
use session::*;

fn terminal(columns: usize, rows: usize) -> Session {
    let config = config::Config::read("", Vec::new());
    Session::new(1, (columns, rows, (8, 16)), 100, config.profiles[0].colors(true), 0.0)
}

fn line(row: &Row) -> String {
    let mut text = String::new();
    row.cells[..row.used()].iter().for_each(|cell| push_cell(&mut text, cell));
    text
}

fn shows(of: &Session) -> Vec<String> {
    let mut all: Vec<String> = (0..of.screen.rows).map(|y| line(of.screen.row(y))).collect();
    while all.last().map_or(false, |it| it.is_empty()) { all.pop(); }
    all
}

fn after(columns: usize, rows: usize, text: &str) -> Session {
    let mut it = terminal(columns, rows);
    it.feed(text.as_bytes(), 0.0);
    it
}

#[test]
fn writes_and_wraps() {
    assert_eq!(shows(&after(5, 3, "hello world")), ["hello", " worl", "d"]);
    assert_eq!(shows(&after(5, 3, "hello\r\nab")), ["hello", "ab"]);
    assert_eq!(shows(&after(5, 2, "a\r\nb\r\nc")), ["b", "c"]);
    assert_eq!(shows(&after(5, 3, "\x1b[?7lhello world")), ["helld"]);
}

#[test]
fn sequences_can_be_cut_anywhere() {
    let text = "\x1b[31;1mré你\x1b[0m\x1b]0;tïtle\x07\x1b[2;3Hx\x1b]8;;http://a.b\x1b\\link\x1b]8;;\x1b\\";
    let whole = after(20, 4, text);
    let mut parts = terminal(20, 4);
    text.as_bytes().iter().for_each(|byte| parts.feed(&[*byte], 0.0));
    for y in 0..4 { assert_eq!(whole.screen.row(y), parts.screen.row(y)); }
    assert_eq!(whole.screen.events, [Event::Name(true, "tïtle".into()), Event::Title("tïtle".into())]);
    assert_eq!(whole.screen.events, parts.screen.events);
    assert_eq!(whole.link_at((1, 4)).unwrap().0, "http://a.b");
    assert!(whole.link_at((1, 2)).is_none());
}

#[test]
fn moves_and_erases() {
    assert_eq!(shows(&after(10, 3, "abcdef\x1b[3D\x1b[K")), ["abc"]);
    assert_eq!(shows(&after(10, 3, "abcdef\x1b[1;3H\x1b[2P")), ["abef"]);
    assert_eq!(shows(&after(10, 3, "abcdef\x1b[1;3H\x1b[2@")), ["ab  cdef"]);
    assert_eq!(shows(&after(10, 3, "abcdef\x1b[1;3H\x1b[2X")), ["ab  ef"]);
    assert_eq!(shows(&after(10, 4, "1\r\n2\r\n3\r\n4\x1b[2;3r\x1b[2;1H\x1b[M")), ["1", "3", "", "4"]);
    assert_eq!(shows(&after(10, 4, "1\r\n2\r\n3\r\n4\x1b[2;3r\x1b[2;1H\x1bM")), ["1", "", "2", "4"]);
    assert_eq!(shows(&after(10, 3, "a\x1b[5b")), ["aaaaaa"]);
    assert_eq!(shows(&after(20, 3, "a\tb\x1b[Zc")), ["a       c"]);
    assert_eq!(shows(&after(10, 3, "\x1b(0lqk\x1b(B")), ["┌─┐"]);
}

#[test]
fn hostile_numbers_are_harmless() {
    for text in ["\x1b[99999999999999A", "\x1b[65535;65535H", "\x1b[65535@", "\x1b[65535L", "\x1b[65535M", "\x1b[65535P", "\x1b[65535S",
        "\x1b[65535T", "\x1b[65535X", "\x1b[a\x1b[65535b", "\x1b[0;0r", "\x1b[5;2r", "\x1b[65535I", "\x1b[65535Z", "\x1b[38;5m", "\x1b[38;2;1m",
        "\x1b[48m", "\x1b[4:9m", "\x1b[;;;;;m", "\x1b]4;999;#fff\x07", "\x1b]1337;File=\x07", "\x1b]1337;File=inline=1:!!!\x07",
        "\x1b]1337;FilePart=\x07", "\x1b]1337;FileEnd\x07", "\x1b]52;c\x07", "\x1b]8\x07", "\x1b]\x07", "\x1bP\x1b\\", "\x1b[<99u", "\x1b[=9;9u",
        "\x1b[?1049h\x1b[65535S\x1b[?1049l", "\x1b]133;D;x\x07", "\x1b]7;file://%\x07", "\x1b]7;file:///%zz%\x07", "你\x1b[D\x1b[P", "你\x1b[2Dx"] {
        for size in [(2, 1), (3, 2), (80, 24)] {
            let mut it = after(size.0, size.1, &format!("ab你{}你x\r\n{}", text, text));
            it.resize((7, 3, (8, 16)));
            it.feed(text.as_bytes(), 0.0);
        }
    }
}

/// Random mixtures of sequences, sizes and letters. Any index that is out of bounds panics.
#[test]
fn noise_is_harmless() {
    let mut seed = 88172645463325252u64;
    let mut next = move |most: usize| { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; (seed % most as u64) as usize };
    let ends: Vec<char> = "@ABCDEFGHIJKLMPSTXZ`abcdefghlmnpqrstu".chars().collect();
    let letters = ['a', '你', '\u{301}', '\n', '\r', '\t', '\u{8}', '🙂', ' ', 'z'];
    for _ in 0..300 {
        let mut it = terminal(2 + next(12), 1 + next(6));
        for step in 0..400 {
            let text = match next(12) {
                0..=4 => format!("\x1b[{};{}{}", next(9), next(9), ends[next(ends.len())]),
                5 => format!("\x1b[?{}{}", [6, 7, 47, 1049, 25, 2026][next(6)], ['h', 'l'][next(2)]),
                6 => format!("\x1b{}", ['7', '8', 'D', 'E', 'M', 'H'][next(6)]),
                7 => ["\x1b]133;A\x07", "\x1b]133;C\x07", "\x1b]133;D;1\x07"][next(3)].into(),
                _ => (0..next(20)).map(|_| letters[next(letters.len())]).collect(),
            };
            it.feed(text.as_bytes(), step as f64);
            match next(20) {
                0 => it.resize((1 + next(14), 1 + next(7), (8, 16))),
                1 => it.search("a"),
                2 => { it.select_all(); it.selected_text(); }
                3 => it.scroll_by(next(9) as i64 - 5),
                4 => it.jump(next(2) == 0),
                5 => it.screen.clear_buffer(),
                6 => it.select_output(),
                _ => {}
            }
            it.record(step as f64);
            it.refresh_search();
            let first = it.top();
            for y in 0..it.screen.rows {
                assert_eq!(it.screen.line(first + y as u64).unwrap().cells.len(), it.screen.columns);
                it.selected_in(first + y as u64);
                it.link_at((first + y as u64, 0));
            }
            assert!(it.screen.cursor.x < it.screen.columns && it.screen.cursor.y < it.screen.rows);
        }
    }
}

#[test]
fn colours() {
    let it = after(20, 2, "\x1b[38;2;1;2;3ma\x1b[38:2::4:5:6mb\x1b[38;5;200mc\x1b[4:3;1md\x1b[0;91me\x1b[38;2;1;2;3;4mf");
    let cells = &it.screen.row(0).cells;
    assert_eq!((cells[0].fg, cells[1].fg, cells[2].fg), (RGB | 0x010203, RGB | 0x040506, INDEXED | 200));
    assert_eq!(cells[3].flags, CURLY | BOLD);
    assert_eq!((cells[4].fg, cells[4].flags), (INDEXED | 9, 0));
    assert_eq!((cells[5].fg, cells[5].flags), (RGB | 0x010203, UNDERLINE));
}

#[test]
fn wide_letters_and_accents() {
    let it = after(5, 3, "ab你你x");
    assert_eq!(shows(&it), ["ab你", "你x"]);
    let it = after(5, 3, "你\x1b[1;2Hx");
    assert_eq!(shows(&it), [" x"]);
    assert_eq!(shows(&after(5, 3, "e\u{301}x")), ["e\u{301}x"]);
    assert_eq!((width_of('a'), width_of('é'), width_of('你'), width_of('🙂'), width_of('\u{301}'), width_of('─')), (1, 1, 2, 2, 0, 1));
}

#[test]
fn full_screen_programs_leave_the_rest_alone() {
    let it = after(10, 3, "one\r\ntwo\x1b[?1049h\x1b[Hvim\x1b[?1049l!");
    assert_eq!(shows(&it), ["one", "two!"]);
}

#[test]
fn wraps_again_when_resized() {
    let mut it = after(10, 4, "0123456789abcdef\r\nxy\r\n$ ls");
    it.resize((6, 4, (8, 16)));
    assert_eq!(shows(&it), ["6789ab", "cdef", "xy", "$ ls"]);
    assert_eq!((it.screen.cursor.x, it.screen.cursor.y), (4, 3));
    it.resize((20, 4, (8, 16)));
    assert_eq!(shows(&it), ["0123456789abcdef", "xy", "$ ls"]);
    assert_eq!((it.screen.cursor.x, it.screen.cursor.y), (4, 2));
    let mut it = after(5, 3, "abcd你e");
    it.resize((10, 3, (8, 16)));
    assert_eq!(shows(&it), ["abcd你e"]);
    let mut it = after(10, 5, "a\r\nb\r\nc");
    it.resize((10, 2, (8, 16)));
    assert_eq!(shows(&it), ["b", "c"]);
    it.resize((10, 5, (8, 16)));
    assert_eq!(shows(&it), ["a", "b", "c"]);
}

#[test]
fn answers_questions() {
    let ask = |text: &str| -> String {
        let mut it = terminal(80, 24);
        it.parser.read(text.as_bytes(), &mut it.screen);
        String::from_utf8(it.screen.replies.clone()).unwrap()
    };
    assert_eq!(ask("\x1b[3;4H\x1b[6n"), "\x1b[3;4R");
    assert_eq!(ask("\x1b[?2026$p\x1b[?9999$p"), "\x1b[?2026;2$y\x1b[?9999;0$y");
    assert_eq!(ask("\x1b]11;#102030\x07\x1b]11;?\x07"), "\x1b]11;rgb:1010/2020/3030\x07");
    assert_eq!(ask("\x1b[>1u\x1b[?u\x1b[<u\x1b[?u"), "\x1b[?1u\x1b[?0u");
    assert_eq!(ask("\x1b[14t\x1b[18t"), "\x1b[4;384;640t\x1b[8;24;80t");
    // Nothing that is printed may read the clipboard.
    assert_eq!(ask("\x1b]52;c;?\x07"), "");
}

#[test]
fn parts_of_commands() {
    let mark = "\x1b]133;A\x07$ \x1b]133;B\x07";
    let mut it = after(40, 12, &format!("{mark}echo one\r\n\x1b]133;C\x07one\r\n\x1b]133;D;0\x07{mark}true\r\n\x1b]133;C\x07\x1b]133;D;0\x07{mark}seq 2\r\n\x1b]133;C\x071\r\n2\r\n\x1b]133;D;0\x07{mark}"));
    it.select_all();
    let (from, to) = it.selected().map(|(from, to)| (from.0, to.0 + 1)).unwrap();
    assert_eq!(more::parts_of(&it, from, to, true, false), "echo one\ntrue\nseq 2");
    assert_eq!(more::parts_of(&it, from, to, false, true), "one\n1\n2");
    assert_eq!(more::parts_of(&it, from, to, true, true), "echo one\none\ntrue\nseq 2\n1\n2");
    it.selection = None;
    it.select_output();
    assert_eq!(it.selected_text().unwrap(), "1\n2");
    let mut it = after(40, 12, &format!("{mark}true\r\n\x1b]133;C\x07\x1b]133;D;0\x07{mark}"));
    it.select_output();
    assert_eq!(it.selected_text(), None);
    let mut it = after(40, 12, &format!("{mark}echo one\r\n\x1b]133;C\x07one\r\n\x1b]133;D;0\x07{mark}true\r\n\x1b]133;C\x07\x1b]133;D;0\x07{mark}seq 2\r\n\x1b]133;C\x071\r\n2\r\n\x1b]133;D;0\x07{mark}"));
    it.select_all();
    // Only what is selected counts.
    assert_eq!(more::parts_of(&it, from + 5, to, false, true), "2");
}

#[test]
fn shell_marks() {
    let mut it = after(20, 6, "\x1b]133;A\x07$ \x1b]133;B\x07false\r\n\x1b]133;C\x07out\r\nput\r\n\x1b]133;D;1\x07\x1b]133;A\x07$ \x1b]133;B\x07");
    assert_eq!(it.screen.row(0).status, 1);
    assert_eq!(it.screen.events, [Event::Prompt, Event::Started, Event::Done(1), Event::Prompt]);
    it.select_output();
    assert_eq!(it.selected_text().unwrap(), "out\nput");
    for _ in 0..20 { it.feed(b"\r\nx", 0.0); }
    it.jump(false);
    assert_eq!(line(it.screen.line(it.top()).unwrap()), "$");
    it.jump(false);
    assert_eq!(line(it.screen.line(it.top()).unwrap()), "$ false");
    it.screen.clear_buffer();
}

#[test]
fn clears_all_but_the_prompt() {
    let mut it = after(20, 4, "1\r\n2\r\n3\r\n4\r\n5\r\n\x1b]133;A\x07$ typed");
    it.screen.clear_buffer();
    assert_eq!(shows(&it), ["$ typed"]);
    assert_eq!((it.screen.cursor.x, it.screen.cursor.y), (7, 0));
    assert_eq!(it.screen.span().1 - it.screen.span().0, 4);
}

#[test]
fn selects() {
    let mut it = after(10, 4, "see /tmp/a-b.c now\r\nend");
    let mut select = |grain, anchor, head| { it.selection = Some(Selection::new(grain, anchor, head)); it.selected_text().unwrap() };
    assert_eq!(select(Grain::Words, (0, 6), (0, 6)), "/tmp/a-b.c");
    assert_eq!(select(Grain::Lines, (1, 0), (1, 0)), "see /tmp/a-b.c now");
    assert_eq!(select(Grain::Letters, (2, 3), (0, 4)), "/tmp/a-b.c now\nend");
    assert_eq!(select(Grain::Block, (0, 1), (2, 3)), "ee\nb.\nnd");
}

#[test]
fn finds_links_in_text() {
    let it = after(40, 3, "go to https://a.b/c?d=1. now");
    assert_eq!(it.link_at((0, 10)), Some(("https://a.b/c?d=1".into(), (0, 6), (0, 23))));
    assert_eq!(it.link_at((0, 2)), None);
}

#[test]
fn searches() {
    let mut it = after(6, 3, "Hello hello\r\nHELLO");
    it.search("hello");
    let search = it.search.as_ref().unwrap();
    assert_eq!(search.matches, [((0, 0), (0, 5)), ((1, 0), (1, 5)), ((2, 0), (2, 5))]);
    assert_eq!(search.current, 2);
    it.search("Hello");
    assert_eq!(it.search.as_ref().unwrap().matches.len(), 1);
    let mut it = after(4, 3, "abcdefgh");
    it.search("de");
    assert_eq!(it.search.as_ref().unwrap().matches, [((0, 3), (1, 1))]);
}

#[test]
fn goes_back_in_time() {
    let mut it = terminal(10, 3);
    for step in 0..50 {
        it.feed(format!("\x1b[2;1H{}", step).as_bytes(), step as f64);
        it.record(step as f64);
    }
    assert_eq!(it.frames.len(), 50);
    assert_eq!(line(&it.frames[7].rows[1]), "7");
    // A row that didn't change is the same one, and not a copy.
    assert!(std::rc::Rc::ptr_eq(&it.frames[7].rows[0], &it.frames[8].rows[0]));
    // Of what came quickly, the end is kept.
    it.feed(b"\x1b[2J", 60.0); it.record(60.0);
    it.feed(b"\x1b[1;1Hseen", 60.01); it.record(60.01);
    it.feed(b"\x1b[2J", 61.0); it.record(61.0);
    assert_eq!(it.frames.len(), 52);
    assert_eq!((line(&it.frames[50].rows[0]).as_str(), it.frames[50].time), ("seen", 60.0));
    it.replay = Some(49);
    it.step_replay(-100);
    assert_eq!(it.replay, Some(0));
}

#[test]
fn keys_send_what_programs_expect() {
    use keys::*;
    let mut modes = MODES;
    let text = |bytes: Vec<u8>| String::from_utf8(bytes).unwrap();
    assert_eq!(text(encode('c' as u32, CONTROL, "\x03", &modes, false)), "\x03");
    assert_eq!(text(encode('é' as u32, 0, "é", &modes, false)), "é");
    assert_eq!(text(encode('b' as u32, ALT, "b", &modes, false)), "\x1bb");
    assert_eq!(text(encode(UP, 0, "", &modes, false)), "\x1b[A");
    assert_eq!(text(encode(UP, CONTROL, "", &modes, false)), "\x1b[1;5A");
    assert_eq!(text(encode(0xffc2, 0, "", &modes, false)), "\x1b[15~");
    assert_eq!(text(encode(BACK_TAB, SHIFT, "", &modes, false)), "\x1b[Z");
    assert_eq!(text(encode(RETURN, SHIFT, "\r", &modes, false)), "\r");
    assert_eq!(text(encode(RETURN, SHIFT, "\r", &modes, true)), "\x1b[13;2u");
    assert_eq!(text(encode('c' as u32, CONTROL, "\x03", &modes, true)), "\x1b[99;5u");
    modes.app_cursor = true;
    assert_eq!(text(encode(UP, 0, "", &modes, false)), "\x1bOA");
}

#[test]
fn shortcuts() {
    use actions::*;
    let usual = Keys::read(&Default::default());
    use keys::*;
    assert_eq!(for_key('D' as u32, LOGO | SHIFT, true, &usual), Some(Action::SplitBelow));
    assert_eq!(for_key('d' as u32, LOGO, true, &usual), Some(Action::SplitBeside));
    assert_eq!(for_key('d' as u32, LOGO, false, &usual), None);
    assert_eq!(for_key('T' as u32, CONTROL | SHIFT, false, &usual), Some(Action::NewTab));
    assert_eq!(for_key('+' as u32, CONTROL | SHIFT, false, &usual), Some(Action::Bigger));
    assert_eq!(for_key('}' as u32, LOGO | SHIFT, true, &usual), Some(Action::NextTab));
    assert_eq!(for_key('c' as u32, CONTROL, true, &usual), None);
    // With Shift, a key of signs comes as its other sign.
    let signs = [(')', Action::RestoreSize), ('?', Action::FindCursor), (':', Action::Autocomplete), ('>', Action::Composer)];
    for (sign, action) in signs { assert_eq!(for_key(sign as u32, CONTROL | SHIFT, false, &usual), Some(action), "{sign}"); }
    let own = actions::Keys::read(&[(String::from("key.new_tab"), String::from("Ctrl+Shift+:"))].into_iter().collect());
    assert_eq!(for_key(':' as u32, CONTROL | SHIFT, false, &own), Some(Action::NewTab));
    // Tabs have more than one, and Tab is another key with Shift.
    let tabs = [(keys::RIGHT, CONTROL | SHIFT, false), (keys::PAGE_DOWN, CONTROL, false), (keys::RIGHT, LOGO, true), (keys::RIGHT, LOGO, false)];
    assert_eq!(tabs.map(|it| for_key(it.0, it.1, it.2, &usual)), [Some(Action::NextTab), Some(Action::NextTab), Some(Action::NextTab), None]);
    assert_eq!([for_key(keys::TAB, CONTROL, false, &usual), for_key(keys::BACK_TAB, CONTROL | SHIFT, false, &usual)], [Some(Action::LastTab), Some(Action::LastTabBack)]);
    // Who chooses another one doesn't want the others.
    let other = actions::Keys::read(&[(String::from("key.next_tab"), String::from("Ctrl+Shift+Y"))].into_iter().collect());
    assert_eq!([for_key(keys::PAGE_DOWN, CONTROL, false, &other), for_key(keys::PAGE_UP, CONTROL, false, &other)], [None, Some(Action::TabBefore)]);
    // The list has the chosen row in it, whatever has room.
    assert_eq!([switch::rows_around(0, 9, 4), switch::rows_around(5, 9, 4), switch::rows_around(8, 9, 4), switch::rows_around(1, 2, 9)], [0..4, 4..8, 5..9, 0..2]);
    // No two entries share a shortcut.
    let all: Vec<_> = entries().collect();
    for (index, one) in all.iter().enumerate() {
        for other in all[index + 1..].iter() {
            assert!(one.other.1 == 0 || one.other != other.other || format!("{:?}", other.action).starts_with("Web"), "{:?} {:?}", one.action, other.action);
            // The browser's menu is only there in sessions that have one.
            let is_web = [one, other].iter().any(|it| format!("{:?}", it.action).starts_with("Web"));
            assert!(one.mac.1 == 0 || is_web || one.mac != other.mac, "{:?} {:?}", one.action, other.action);
        }
    }
}

#[test]
fn splits() {
    let area = Area { x: 0, y: 0, width: 101, height: 50 };
    let mut root = Node::Pane(1);
    root.split(1, 2, true);
    root.split(2, 3, false);
    let places = root.places(area, 1);
    assert_eq!(places.panes.iter().map(|it| (it.0, it.1.x, it.1.y, it.1.width)).collect::<Vec<_>>(), [(1, 0, 0, 50), (2, 51, 0, 50), (3, 51, 26, 50)]);
    assert_eq!(layout::neighbour(&places.panes, 1, 1, 0), Some(2));
    assert_eq!(layout::neighbour(&places.panes, 3, 0, -1), Some(2));
    assert_eq!(layout::neighbour(&places.panes, 3, -1, 0), Some(1));
    assert_eq!(layout::neighbour(&places.panes, 1, -1, 0), None);
    let root = root.without(1).unwrap();
    assert_eq!(root.panes(), [2, 3]);
    assert!(root.without(2).unwrap().without(3).is_none());
}

#[test]
fn reads_images() {
    // Each was written by Python's zlib, in tests/run.sh: kinds, depths, filters and interlacing.
    let folder = std::env::var("IMAGES").unwrap();
    let mut count = 0;
    for file in std::fs::read_dir(&folder).unwrap() {
        let path = file.unwrap().path();
        if path.extension().map_or(true, |it| it != "png") { continue; }
        let data = std::fs::read(&path).unwrap();
        let wanted: Vec<u32> = std::fs::read(path.with_extension("argb")).unwrap().chunks(4).map(|it| u32::from_le_bytes(it.try_into().unwrap())).collect();
        let (width, height, pixels) = image::decode(&data).unwrap_or_else(|| panic!("{path:?}"));
        assert_eq!((width * height, &pixels), (wanted.len(), &wanted), "{path:?}");
        // Damaged ones may fail, but not crash.
        // Every third byte of the small ones. A large one takes much longer each time, so it gets 300 places.
        let step = if data.len() < 10_000 { 3 } else { data.len() / 300 };
        for at in (0..data.len()).step_by(step) {
            let mut bad = data.clone();
            bad[at] ^= 0x55;
            image::decode(&bad);
            image::decode(&data[..at]);
        }
        count += 1;
    }
    assert!(count >= 8);
}

#[test]
fn shows_images() {
    let folder = std::env::var("IMAGES").unwrap();
    let name = std::fs::read_dir(&folder).unwrap().map(|it| it.unwrap().path()).find(|it| it.extension().map_or(false, |it| it == "png")).unwrap();
    const SET: &[u8] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let data = std::fs::read(name).unwrap();
    let mut text = String::new();
    for chunk in data.chunks(3) {
        let bits = (0..3).fold(0u32, |sum, at| sum << 8 | *chunk.get(at).unwrap_or(&0) as u32);
        for at in 0..4 { text.push(if at <= chunk.len() { SET[(bits >> (18 - at * 6) & 63) as usize] as char } else { '=' }); }
    }
    assert_eq!(image::from_base64(text.as_bytes()), data);
    let it = after(20, 6, &format!("a\x1b]1337;File=inline=1;width=4;height=2;preserveAspectRatio=0:{}\x07b", text));
    assert_eq!(it.screen.images.len(), 1);
    assert_eq!((it.screen.images[0].width, it.screen.images[0].height), (32, 32));
    assert!(it.screen.row(0).cells[1].flags & IMAGE != 0 && it.screen.row(1).cells[4].flags & IMAGE != 0);
    assert_eq!(it.screen.row(1).cells[5].letter, 'b');
    // One that isn't inline is a download, and is ignored.
    assert!(after(20, 6, &format!("\x1b]1337;File=name=eA==:{}\x07", text)).screen.images.is_empty());
}

#[test]
fn settings() {
    let read = |text: &str| config::Config::read(text, Vec::new());
    let config = read("font = SF Mono\nsize = 15\n# size = 99\nopacity 0.5\nbackground #102030\ncolor1   #ff0000\nscrollback = -4\nword_characters = =/#");
    let main = &config.profiles[0];
    assert_eq!((main.font.as_str(), main.size, main.style.opacity, main.scrollback), ("SF Mono", Some(15.0), 0.5, 10000));
    assert_eq!((main.name.as_str(), config.word_characters.as_str()), ("Default", "=/#"));
    assert_eq!((read("size = nan").profiles[0].size, read("size = 900").profiles[0].size, read("shell = /bin/x").profiles[0].start()), (None, Some(96.0), "custom"));
    let colors = main.colors(true);
    assert_eq!((colors.back, colors.table[1], colors.table[196], colors.table[255]), (0xff102030, 0xffff0000, 0xffff0000, 0xffeeeeee));
    // The file that iTerm2 would write says the same, and a colour goes before the file it is in, wherever its line is.
    let file = std::env::temp_dir().join(format!("openterm2-{}.itermcolors", std::process::id()));
    std::fs::write(&file, config::write_iterm(&colors)).unwrap();
    let again = read(&format!("color2 = #010203\ncolors = {}", file.display())).profiles[0].colors(false);
    assert_eq!((again.back, again.table[1], again.table[2], again.text, again.selection), (colors.back, colors.table[1], 0xff010203, colors.text, colors.selection));
    std::fs::write(&file, "<plist version=\"1.0\"><dict><key>Ansi 3 Color</key><dict><key>Color Space</key><string>sRGB</string>
        <key>Blue Component</key><real>0</real><key>Green Component</key><real>0.5</real><key>Red Component</key><real>1</real></dict>
        <key>Background Color</key><dict><key>Blue Component</key><real>1</real><key>Green Component</key><real>1</real>
        <key>Red Component</key><real>1</real></dict></dict></plist>").unwrap();
    let colors = read(&format!("colors = {}", file.display())).profiles[0].colors(true);
    std::fs::remove_file(file).unwrap();
    assert_eq!((colors.table[3], colors.back), (0xffff8000, 0xffffffff));
    let two = read("separate_colors = yes\ncolors = dracula\nlight.colors = Solarized Light\nlight.color1 = #000001");
    assert_eq!((two.profiles[0].colors(true).back, two.profiles[0].colors(false).back, two.profiles[0].colors(false).table[1]), (0xff282a36, 0xfffdf6e3, 0xff000001));
}

#[test]
fn profiles() {
    use config::{Config, edit};
    let text = "# Mine\nsize = 12\n\n# columns = 100\n[Server]\n  size = 20 \ncommand = ssh a.b\n\n[Other]\nrows = 9\n";
    let config = Config::read(text, Vec::new());
    let names: Vec<&str> = config.profiles.iter().map(|it| it.name.as_str()).collect();
    assert_eq!((names, config.main), (vec!["Default", "Server", "Other"], 0));
    let server = config.profile("Server");
    assert_eq!((server.size, server.start(), server.rows, config.profile("Other").rows, config.profile("gone").size), (Some(20.0), "login", 30, 9, Some(12.0)));
    // Changes stay in their profile, below the note about them if there is one, and keep everything else.
    assert_eq!(edit(text, None, "size", Some("13")), text.replace("size = 12", "size = 13"));
    assert_eq!(edit(text, Some("Server"), "size", Some("21")), text.replace("  size = 20 ", "size = 21"));
    assert_eq!(edit(text, None, "columns", Some("90")), text.replace("# columns = 100\n", "# columns = 100\ncolumns = 90\n"));
    assert_eq!(edit(text, Some("Server"), "rows", Some("5\n6")), text.replace("a.b\n", "a.b\nrows = 5 6\n"));
    assert_eq!(edit(text, Some("Server"), "size", None), text.replace("  size = 20 \n", ""));
    assert_eq!(edit(text, Some("None"), "size", None), text);
    assert_eq!(edit("", None, "size", Some("9")), "size = 9\n");
    assert_eq!(edit("size = 1\nsize = 2", None, "size", None), "");
    assert_eq!(config::remove_profile(text, "Server"), text.replace("[Server]\n  size = 20 \ncommand = ssh a.b\n\n", ""));
    let copy = config::add_profile(text, "Copy", Some(Some("Server")));
    assert_eq!(Config::read(&copy, Vec::new()).profile("Copy").values.get("command"), "ssh a.b");
    // The command line goes before the file, for the profile that opens.
    let given = Config::read(&format!("default_profile = Server\n{}", text), vec![("size".into(), "33".into())]);
    assert_eq!((given.main, given.profile("Server").size), (1, Some(33.0)));
}

#[test]
fn shortcuts_have_names() {
    use actions::*;
    use keys::{ALT, CONTROL, LOGO, SHIFT};
    for entry in entries() {
        for keys in [entry.mac, entry.other] {
            assert!(keys.1 == 0 || parse(&spell(keys)) == Some(keys), "{:?}", entry.action);
        }
    }
    assert_eq!((parse("ctrl + shift + y"), parse("Ctrl++"), parse("F5"), parse("Hyper+x"), parse("none")),
        (Some((CONTROL | SHIFT, 'y' as u32)), Some((CONTROL, '=' as u32)), Some((0, 0xffc2)), None, Some((0, 0))));
    assert_eq!((id(Action::NewTab), spell_mac((LOGO | SHIFT, 'd' as u32)).as_str()), (String::from("new_tab"), "⇧⌘D"));
    assert_eq!((shortcut('a' as u32, SHIFT), shortcut('A' as u32, CONTROL | SHIFT), shortcut(0xffe1, CONTROL)), (None, Some((CONTROL | SHIFT, 'a' as u32)), None));
    let keys = Keys::read(&[("key.new_tab".to_string(), "Ctrl+Shift+Y".to_string()), ("tab_select_key".to_string(), "ctrl".to_string())].into_iter().collect());
    assert_eq!(for_key('Y' as u32, CONTROL | SHIFT, false, &keys), Some(Action::NewTab));
    assert_eq!((for_key('T' as u32, CONTROL | SHIFT, false, &keys), for_key('t' as u32, LOGO, true, &keys)), (None, Some(Action::NewTab)));
    assert_eq!((for_key('2' as u32, CONTROL, false, &keys), for_key('2' as u32, ALT, false, &keys)), (Some(Action::ShowTab(1)), None));
}

/// The settings window, with files. tests/run.sh gives these a folder of their own.
#[test]
#[ignore]
fn changes_settings() {
    use app::Request;
    let mut app = app::App::new(&["--folder=/usr".to_string()], false);
    app.set_frame(":close", false);
    app.open_first();
    let value = |app: &mut app::App, name: &str| -> String {
        let text = app.settings();
        let line = text.lines().find(|it| it.split('\t').nth(1) == Some(name)).unwrap_or_else(|| panic!("no {name}"));
        String::from(line.split('\t').nth(2).unwrap())
    };
    let file = || std::fs::read_to_string(config::path()).unwrap_or_default();
    // Every line has all of its fields, and every name is there once, apart from the raw list of all.
    let text = app.settings();
    assert!(text.lines().all(|it| it.split('\t').count() == 7), "{text}");
    let mut names: Vec<&str> = text.lines().filter(|it| !["raw", "page", "tab"].iter().any(|kind| it.starts_with(kind))).filter_map(|it| it.split('\t').nth(1)).filter(|it| !it.is_empty()).collect();
    let count = names.len();
    names.sort();
    names.dedup();
    assert_eq!(names.len(), count);
    // Every setting that there is can be reached, and is one that something reads.
    for (name, _) in config::GLOBAL.iter().chain(config::PROFILE.iter()) {
        let shown = match *name { "opacity" => "transparency", "colors" => "!preset", "default_profile" => "!more", "shell" | "command" | "url" | "web_private" => "start", "default_arrangement" => "!default_arrangement", "status_components" | "status_style" => "!status_bar", name => name };
        assert!(names.contains(&shown), "{name} isn't in the window");
    }

    app.set("copy_on_select", "yes");
    assert_eq!((value(&mut app, "copy_on_select").as_str(), file().as_str()), ("yes", "copy_on_select = yes\n"));
    app.set("copy_on_select", "");
    app.set("transparency", "25");
    assert_eq!((file().as_str(), value(&mut app, "transparency").as_str()), ("opacity = 0.75\n", "25"));
    assert!(app.requests.contains(&Request::Settings));
    app.set("size", "20");
    assert_eq!(app.text_size(), 20.0);
    app.set("!preset", "Nord");
    app.set("color1", "#123456");
    assert_eq!((value(&mut app, "background"), value(&mut app, "color1,color9")), ("#2e3440".into(), "#123456,#bf616a".into()));
    app.set("!preset", "Dracula");
    assert_eq!(value(&mut app, "color1,color9"), "#ff5555,#ff6e6e");

    // Another profile, with a name of its own. Terminals of the first one stay as they are.
    app.set("!add", "");
    app.set("!name", "Se[r]ver");
    app.set("size", "30");
    assert_eq!((value(&mut app, "*profile").as_str(), app.text_size()), ("Server", 20.0));
    assert!(file().ends_with("\n[Server]\nsize = 30\n"), "{}", file());
    app.set("!more", "default");
    app.set("!name", "Host");
    app.set("!more", "duplicate");
    assert_eq!((value(&mut app, "*profile").as_str(), value(&mut app, "size").as_str()), ("Host Copy", "30"));
    assert!(file().contains("default_profile = Host\n") && labels(&mut app).iter().any(|it| it == "Host Copy"));
    app.set("!remove", "");
    assert_eq!(value(&mut app, "*profile"), "Default");
    app.set("!name", "First");
    assert_eq!((value(&mut app, "*profile").as_str(), app.text_size()), ("First", 20.0));

    // A shortcut that another action had.
    app.set("key.new_tab", "Ctrl+Shift+N");
    assert_eq!((value(&mut app, "key.new_tab").as_str(), value(&mut app, "key.new_window").as_str()), ("Ctrl+Shift+N", ""));
    app.set("!reset_keys", "");
    assert_eq!((value(&mut app, "key.new_tab").as_str(), value(&mut app, "key.new_window").as_str()), ("Ctrl+Shift+T", "Ctrl+Shift+N"));

    // A person writes the file while the window is open.
    std::fs::write(config::path(), format!("rows = 7\n{}", file())).unwrap();
    app.set("columns", "70");
    assert_eq!((value(&mut app, "rows"), value(&mut app, "columns")), ("7".into(), "70".into()));

    // The windows as they are, and again.
    let one = app.requests.iter().find_map(|it| if let Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
    for action in [actions::Action::SplitBeside, actions::Action::SplitBelow, actions::Action::NewTab] { app.choose(one, actions::number_of(action)); }
    app.set("!save", "My/work");
    let saved = std::fs::read_to_string(format!("{}/arrangements/My work", config::folder())).unwrap();
    let field = |line: &str, name: &str| json::Json::read(line.split_once(' ').unwrap().1).unwrap().get(name).cloned().unwrap_or_default().plain();
    let kinds: Vec<&str> = saved.lines().map(|it| it.split(' ').next().unwrap()).collect();
    assert_eq!(kinds, ["window", "tab", "split", "pane", "split", "pane", "pane", "tab", "pane"]);
    let panes: Vec<(String, String)> = saved.lines().filter(|it| it.starts_with("pane ")).map(|it| (field(it, "profile"), field(it, "folder"))).collect();
    assert_eq!(panes, [("First", "/usr"), ("First", "/usr"), ("First", "/usr"), ("Host", "/usr")].map(|it| (it.0.to_string(), it.1.to_string())));
    // Files of older versions still open.
    std::fs::write(format!("{}/arrangements/Old", config::folder()), "window 800 500\ntab 0\nsplit beside 0.5\npane 0 First\t/usr\npane 1 First\t/usr\ntab 1\npane 1 Host\t/usr\n").unwrap();
    app.requests.clear();
    app.set("!restore", "Old");
    let old = app.requests.iter().find_map(|it| if let Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
    assert_eq!(app.tabs(old).lines().count(), 2);
    app.set("!remove_arrangement", "Old");
    app.requests.clear();
    app.set("!restore", "My work");
    let two = app.requests.iter().find_map(|it| if let Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
    assert_eq!(app.tabs(two).lines().count(), 2);
    app.set("startup", "arrangement");
    app.set("!default_arrangement", "My work");
    let mut again = app::App::new(&[], false);
    again.open_first();
    let three = again.requests.iter().find_map(|it| if let Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
    assert_eq!(again.tabs(three).lines().count(), 2);
    app.set("!remove_arrangement", "My work");
    assert!(!std::path::Path::new(&format!("{}/arrangements/My work", config::folder())).exists());

    // A link to a file elsewhere stays one.
    let elsewhere = format!("{}/elsewhere", config::folder());
    std::fs::rename(config::path(), &elsewhere).unwrap();
    std::os::unix::fs::symlink(&elsewhere, config::path()).unwrap();
    app.set("rows", "8");
    assert!(std::fs::symlink_metadata(config::path()).unwrap().is_symlink() && std::fs::read_to_string(&elsewhere).unwrap().contains("rows = 8"));
}

#[test]
fn moves_tabs() {
    use app::Request;
    let mut app = app::App::new(&["--folder=/usr".to_string()], false);
    app.has_own_controls = true;
    app.open_window();
    app.plan();
    let one = app.requests.iter().find_map(|it| if let Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
    assert!(app.requests.contains(&Request::Tabs(one)));
    let new_tab = actions::number_of(actions::Action::NewTab);
    app.choose(one, new_tab);
    app.choose(one, new_tab);
    let tabs = |app: &mut app::App, window: u64| -> Vec<(u64, bool)> {
        app.tabs(window).lines().map(|it| { let mut parts = it.split('\t').skip(1); (parts.next().unwrap().parse().unwrap(), parts.next() == Some("1")) }).collect()
    };
    let all = tabs(&mut app, one);
    let (a, b, c) = (all[0].0, all[1].0, all[2].0);
    assert_eq!(all, [(a, false), (b, false), (c, true)]);
    // Moving one doesn't show another.
    app.place_tab(c, one, 0);
    assert_eq!(tabs(&mut app, one), [(c, true), (a, false), (b, false)]);
    app.place_tab(a, one, 9);
    assert_eq!(tabs(&mut app, one), [(c, true), (b, false), (a, false)]);
    app.show_tab_by_id(a);
    let two = app.open_empty_window();
    // A window without tabs is there for a moment only, but nothing may fail then.
    app.moved(two, 5.0, 5.0, 0);
    app.button(two, 0, true, 1, 5.0, 5.0, 0);
    app.focus(two, true);
    assert!(app.draw(two).is_none() && labels(&mut app).iter().any(|it| it == "New Tab") && !app.key(two, 0x61, 0, "a"));
    app.place_tab(a, two, 0);
    assert_eq!((tabs(&mut app, one), tabs(&mut app, two)), (vec![(c, false), (b, true)], vec![(a, true)]));
    app.requests.clear();
    app.place_tab(b, two, 0);
    app.place_tab(c, two, 1);
    assert!(app.requests.contains(&Request::Close(one)));
    assert_eq!(tabs(&mut app, two), [(b, false), (c, true), (a, false)]);
    app.close_tab_by_id(c);
    assert_eq!(tabs(&mut app, two).len(), 2);
    app.place_tab(99, two, 0);
    app.close_window(two);
    assert!(app.is_empty());
}

#[test]
fn takes_the_desktops_font() {
    let mut app = app::App::new(&["--set=size=20".to_string()], false);
    app.set_font("DejaVu Sans Mono", 15.0);
    app.open_window();
    assert_eq!(app.text_size(), 20.0);
    let mut app = app::App::new(&[], false);
    app.open_window();
    app.set_font("DejaVu Sans Mono", 15.0);
    assert_eq!(app.text_size(), 15.0);
    // One that isn't there, and one that isn't for terminals.
    for name in ["No Such Font", "DejaVu Sans"] {
        let mut book = glyphs::Book::new(name);
        let font = book.face(0).unwrap();
        assert_eq!(font.advance(font.glyph('i')), font.advance(font.glyph('W')), "{name}");
    }
}

/// The labels of all entries of the menus.
fn labels(app: &mut app::App) -> Vec<String> {
    app.menus().into_iter().map(|it| it.label).collect()
}

/// An app with settings, and the shell of its first window. tests/run.sh gives these a folder of their own.
struct Desk {
    app: app::App,
    watched: std::collections::BTreeSet<i32>,
    asked: Vec<app::Request>,
    window: u64,
}

#[repr(C)]
struct Poll { fd: i32, events: i16, revents: i16 }
unsafe extern "C" {
    fn poll(all: *mut Poll, count: std::ffi::c_ulong, milliseconds: i32) -> i32;
}

impl Desk {
    /// `settings` are lines of the file, and the command is what runs.
    fn new(settings: &str, command: &str) -> Desk {
        let mut arguments: Vec<String> = settings.lines().map(|it| format!("--set={it}")).collect();
        arguments.push("--folder=/usr".into());
        if !command.is_empty() { arguments.extend(["-e", "/bin/sh", "-c", command].map(String::from)); }
        let mut desk = Desk { app: app::App::new(&arguments, false), watched: Default::default(), asked: Vec::new(), window: 0 };
        desk.app.open_first();
        desk.take();
        desk.window = desk.asked.iter().find_map(|it| if let app::Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
        desk.app.resize(desk.window, 800, 480, 1.0);
        desk.app.focus(desk.window, true);
        desk
    }

    fn take(&mut self) {
        self.app.plan();
        for request in std::mem::take(&mut self.app.requests) {
            if let app::Request::Watch(fd, on) = &request {
                if *on { self.watched.insert(*fd); } else { self.watched.remove(fd); }
            }
            self.asked.push(request);
        }
    }

    /// Does what a host does until something is true, for 5 seconds at most.
    fn until(&mut self, test: impl Fn(&Desk) -> bool) -> bool {
        let start = std::time::Instant::now();
        while start.elapsed().as_secs() < 5 {
            self.take();
            if test(self) { return true; }
            let mut all: Vec<Poll> = self.watched.iter().map(|fd| Poll { fd: *fd, events: 1, revents: 0 }).collect();
            unsafe { poll(all.as_mut_ptr(), all.len() as _, 10) };
            for it in all.iter().filter(|it| it.revents != 0) { self.app.ready(it.fd); }
            self.app.tick();
        }
        false
    }

    fn shows(&mut self, text: &str) -> bool { self.until(|desk| desk.app.active_text().contains(text)) }
    fn has(&self, test: impl Fn(&app::Request) -> bool) -> bool { self.asked.iter().any(test) }
    fn click(&mut self, button: u32, x: f64, y: f64, times: u32) {
        self.app.button(self.window, button, true, times, x, y, 0);
        self.app.button(self.window, button, false, times, x, y, 0);
        self.take();
    }
    fn pixels(&mut self) -> Vec<u32> { self.app.draw(self.window).unwrap().2.to_vec() }
}

#[test]
#[ignore]
fn settings_for_programs() {
    use app::Request;
    // What happens at the end.
    let mut desk = Desk::new("after_end = keep", "echo done");
    assert!(desk.shows("ended with status 0") && !desk.app.is_empty());
    let mut desk = Desk::new("", "echo done; sleep 0.1");
    assert!(desk.until(|desk| desk.app.is_empty()));
    let mut desk = Desk::new("after_end = restart\nshell = /bin/sh", "sleep 2.1");
    assert!(desk.until(|desk| desk.app.active_text().contains(['$', '#'])));

    // The bell, the clipboard, notifications and titles.
    let noisy = "printf '\\a\\033]52;c;aGk=\\007\\033]0;mine\\007'; echo ok; sleep 9";
    let mut desk = Desk::new("", noisy);
    assert!(desk.shows("ok") && desk.has(|it| matches!(it, Request::Bell(_))) && desk.has(|it| *it == Request::Copy(0, "hi".into())));
    assert!(desk.has(|it| matches!(it, Request::Title(_, title) if title == "mine")));
    let mut desk = Desk::new("silence_bell = yes\nclipboard_access = no\nchange_title = no\nvisual_bell = yes", noisy);
    assert!(desk.shows("ok") && !desk.has(|it| matches!(it, Request::Bell(_) | Request::Copy(..))));
    assert!(!desk.has(|it| matches!(it, Request::Title(_, title) if title == "mine")));

    // The mouse belongs to the program, unless the settings say no.
    let mouse = "printf '\\033[?1000h'; echo ok; sleep 9";
    for (settings, is_ours) in [("", true), ("right_click_reported = yes", false), ("right_click_reported = yes\nmouse_reporting = no", true)] {
        let mut desk = Desk::new(settings, mouse);
        assert!(desk.shows("ok"));
        desk.click(2, 100.0, 100.0, 1);
        assert_eq!(desk.has(|it| matches!(it, Request::Context(..))), is_ours);
    }

    // Keys.
    for (settings, sent) in [("", "^?"), ("backspace_is_h = yes", "^H")] {
        let mut desk = Desk::new(settings, "stty -icanon -echo; echo ok; exec cat -v");
        assert!(desk.shows("ok"));
        desk.app.key(desk.window, keys::BACKSPACE, 0, "");
        assert!(desk.shows(sent), "{settings}");
    }

    // The variable for programs, the first text, the folder and the log.
    let logs = format!("{}/logs", config::folder());
    let mut desk = Desk::new(&format!("term = vt100\nshell = /bin/sh\nstart_in = home\nsend_text = echo $TERM-$PWD-\nlog = yes\nlog_folder = {logs}"), "");
    assert!(desk.shows("vt100-/usr-"), "the folder of the command line goes first: {}", desk.app.active_text());
    desk.app.choose(desk.window, actions::number_of(actions::Action::NewTab));
    let home = format!("vt100-{}-", std::env::var("HOME").unwrap());
    assert!(desk.until(|desk| desk.app.active_text().replace('\n', "").contains(&home)), "{}", desk.app.active_text());
    let log = std::fs::read_dir(&logs).unwrap().flatten().find(|it| std::fs::read_to_string(it.path()).unwrap().contains("vt100-/usr-")).unwrap();
    assert_eq!(std::os::unix::fs::PermissionsExt::mode(&log.metadata().unwrap().permissions()) & 0o777, 0o600);
    let mut desk = Desk::new("start = command\ncommand = echo from-$((40 + 2)); sleep 9", "");
    assert!(desk.shows("from-42"));
}

#[test]
#[ignore]
fn settings_for_windows() {
    use app::Request;
    let words = "printf 'one two-three\\n\\033[30mdark\\033[0m\\n'; sleep 9";
    // Selecting. The second word starts in the fifth cell.
    for (settings, word, both) in [("", "two-three", false), ("copy_on_select = yes\ncopy_newline = yes\nword_characters = _", "two\n", true)] {
        let mut desk = Desk::new(settings, words);
        assert!(desk.shows("dark"));
        desk.click(0, 12.0 + 4.5 * desk.app.text_size() as f64 * 0.62, 12.0, 2);
        assert!(desk.has(|it| *it == Request::Copy(1, word.into())), "{:?}", desk.asked.last());
        assert_eq!(desk.has(|it| matches!(it, Request::Copy(0, _))), both);
    }
    // Buttons.
    for (settings, wanted) in [("", 0), ("right_click = paste", 1), ("right_click = none\nmiddle_click = none", 2)] {
        let mut desk = Desk::new(settings, words);
        desk.click(2, 100.0, 100.0, 1);
        let got = if desk.has(|it| matches!(it, Request::Context(..))) { 0 } else if desk.has(|it| matches!(it, Request::Paste(_, 1))) { 1 } else { 2 };
        desk.asked.clear();
        desk.click(1, 100.0, 100.0, 1);
        assert_eq!((got, desk.has(|it| matches!(it, Request::Paste(..)))), (wanted, wanted != 2));
    }
    // Margins and spacing take their room from the text.
    let size = |settings: &str| -> Vec<usize> {
        let mut desk = Desk::new(settings, "sleep 0.3; stty size; sleep 9");
        assert!(desk.until(|desk| desk.app.active_text().trim().contains(' ')));
        desk.app.active_text().split_whitespace().map(|it| it.parse().unwrap()).collect()
    };
    let (usual, wide, spaced) = (size(""), size("margin_x = 60\nmargin_y = 60"), size("column_width = 200\nline_height = 200"));
    assert!(wide[0] < usual[0] && wide[1] < usual[1], "{usual:?} {wide:?}");
    assert!(spaced[0] <= usual[0] / 2 + 1 && spaced[1] <= usual[1] / 2 + 1, "{usual:?} {spaced:?}");

    // What the picture shows. Rows are counted from the top, and the ground is the usual one.
    let bright = |color: &u32| (color >> 16 & 255) + (color >> 8 & 255) + (color & 255);
    let picture = |settings: &str| -> Vec<u32> {
        let mut desk = Desk::new(settings, words);
        assert!(desk.shows("dark"));
        desk.pixels()
    };
    let usual = picture("color0 = #202022");
    let line = |all: &[u32]| all[800 * 24..800 * 38].iter().map(bright).max().unwrap();
    assert!(line(&picture("color0 = #202022\ncontrast = 60")) > line(&usual) + 200);
    assert!(picture("cursor_guide = #ff0000").contains(&0xffff0000) && !usual.contains(&0xffff0000));
    assert!(picture("background = #123456").contains(&0xff123456));
    assert_eq!(picture("opacity = 0.5\nbackground = #000000")[800 * 400 + 400], 0x80000000);
    // A box, a line below and a bar cover fewer and fewer pixels.
    let cursor = |shape: &str| picture(&format!("cursor = #00ff00\ncursor_shape = {shape}")).iter().filter(|it| **it == 0xff00ff00).count();
    assert!(cursor("box") > cursor("bar") && cursor("bar") > 5 && cursor("underline") > 5);
    // The bell that is seen goes again by itself.
    let mut desk = Desk::new("visual_bell = yes\nsilence_bell = yes", "sleep 0.2; echo x; printf '\\a'; sleep 9");
    desk.pixels();
    let ground = desk.pixels()[800 * 400 + 400];
    assert!(desk.shows("x"));
    let mut seen = false;
    for _ in 0..40 {
        desk.until(|_| true);
        seen |= desk.pixels()[800 * 400 + 400] != ground;
        std::thread::sleep(std::time::Duration::from_millis(10));
        desk.app.tick();
    }
    assert!(seen && desk.pixels()[800 * 400 + 400] == ground);

    // Tabs, and which pane has the keyboard.
    for (settings, order) in [("", [1, 3, 2]), ("tabs_at_end = yes", [1, 2, 3])] {
        let mut desk = Desk::new(settings, "sleep 9");
        desk.app.has_own_controls = true;
        desk.app.choose(desk.window, actions::number_of(actions::Action::NewTab));
        let ids = |app: &mut app::App| -> Vec<u64> { app.tabs(desk.window).lines().map(|it| it.split('\t').nth(1).unwrap().parse().unwrap()).collect() };
        let two = ids(&mut desk.app);
        desk.app.show_tab_by_id(two[0]);
        desk.app.choose(desk.window, actions::number_of(actions::Action::NewTab));
        let all = ids(&mut desk.app);
        let mut sorted = all.clone();
        sorted.sort();
        assert_eq!(all, order.map(|it| sorted[it - 1]), "{settings}");
    }
    for (settings, follows) in [("", false), ("focus_follows_mouse = yes", true)] {
        let mut desk = Desk::new(settings, "echo first; sleep 9");
        assert!(desk.shows("first"));
        desk.app.choose(desk.window, actions::number_of(actions::Action::SplitBeside));
        desk.app.moved(desk.window, 100.0, 100.0, 0);
        assert_eq!(desk.app.active_text().contains("first"), follows);
    }

    // Closing.
    for (settings, command, asks) in [
        ("", "sleep 9", false), ("confirm_close = always", "sleep 9", true), ("", "sleep 9; true", false),
        ("shell = /bin/sh\nsend_text = sleep 9", "", true), ("shell = /bin/sh\nsend_text = sleep 9\nignored_jobs = vim, sleep", "", false),
        ("shell = /bin/sh\nsend_text = sleep 9\nconfirm_close = never", "", false),
    ] {
        let mut desk = Desk::new(settings, command);
        desk.app.has_own_controls = true;
        if command.is_empty() {
            assert!(desk.shows("sleep"));
            let start = std::time::Instant::now();
            desk.until(|_| start.elapsed().as_millis() > 300);
        }
        desk.app.close_window(desk.window);
        desk.take();
        assert_eq!(desk.has(|it| matches!(it, Request::Ask(..))), asks, "{settings} {command}");
    }
    let mut desk = Desk::new("confirm_close_many = yes", "sleep 9");
    desk.app.has_own_controls = true;
    desk.app.choose(desk.window, actions::number_of(actions::Action::SplitBeside));
    desk.app.close_window(desk.window);
    desk.take();
    assert!(desk.has(|it| matches!(it, Request::Ask(_, text) if text == "Close these 2 sessions?")));
}

/// What is typed as an address, and the rules that block sites.
#[test]
fn understands_addresses() {
    let search = "https://find.test/?q=%s";
    for (typed, wanted) in [
        ("example.com", "https://example.com"), ("example.com/a?b#c", "https://example.com/a?b#c"), ("localhost:8000/x", "http://localhost:8000/x"),
        ("192.168.0.1", "http://192.168.0.1"), ("http://a.b", "http://a.b"), ("about:blank", "about:blank"), ("two words", "https://find.test/?q=two%20words"),
        ("word", "https://find.test/?q=word"), ("a&b", "https://find.test/?q=a%26b"), ("what is rust?", "https://find.test/?q=what%20is%20rust%3F"), ("/etc/hosts", "file:///etc/hosts"), ("", ""),
    ] {
        assert_eq!(web::address_of(typed, search), wanted, "{typed}");
    }
    let rules = json::Json::read(&web::block_rules("# note\nads.test\n\nodd\"name\nother.test\n-other.test\n")).expect("rules are JSON");
    assert_eq!(rules.items().len(), 1);
    assert_eq!(rules.items()[0].get("trigger").unwrap().text("url-filter"), "^https?://([^/]+\\.)?ads\\.test[:/]");
}

#[test]
#[ignore = "opens a shell, so it has to have a folder of its own"]
fn what_is_behind_a_window() {
    use app::{App, Request};
    // What the host is told last: 0 is nothing, 1 the desktop, and 2 the desktop blurred.
    let told = |text: &str, can: bool, steps: &dyn Fn(&mut App, u64)| {
        let mut app = App::new(&[], false);
        app.can_blur = can;
        app.config = config::Config::read(text, Vec::new());
        app.open_first();
        let id = app.requests.iter().find_map(|it| if let Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
        app.plan();
        steps(&mut app, id);
        app.plan();
        app.requests.iter().rev().find_map(|it| if let Request::Ground(own, kind) = it { assert_eq!(*own, id); Some(*kind) } else { None })
    };
    let nothing = |_: &mut App, _: u64| {};
    assert_eq!(told("", true, &nothing), None);
    assert_eq!(told("blur = yes", true, &nothing), None);
    assert_eq!(told("opacity = 0.5", true, &nothing), Some(1));
    assert_eq!(told("opacity = 0.5\nblur = yes", true, &nothing), Some(2));
    assert_eq!(told("opacity = 0.5\nblur = yes", false, &nothing), Some(1));
    assert_eq!(told("opacity = 0.5\nblur = yes\nuse_opacity = no", true, &nothing), None);
    // The menu View turns it off and on.
    assert_eq!(told("opacity = 0.5\nblur = yes", true, &|app, id| app.choose(id, actions::number_of(actions::Action::Transparency))), Some(0));
    // The minimal title bar has the opacity of the terminal.
    let bar = |text: &str| {
        let mut app = App::new(&[], false);
        app.config = config::Config::read(text, Vec::new());
        app.open_first();
        let id = app.requests.iter().find_map(|it| if let Request::Open(id, _, _) = it { Some(*id) } else { None }).unwrap();
        app.frame_text(id).split('\t').nth(1).unwrap().to_string()
    };
    assert_eq!(bar("title_bar = minimal\nbackground = #204060\nopacity = 0.5"), "rgba(32, 64, 96, 0.50)");
    assert_eq!(bar("title_bar = minimal\nbackground = #204060"), "#204060");
}

#[test]
fn title_bars_with_tabs() {
    use frame::{Button::*, Frame, edge_name, edges_at};
    assert_eq!(Frame::read("close,minimize,maximize:", true), Frame { left: vec![Close, Minimize, Maximize], right: vec![], has_edges: true });
    // What nobody knows, and what is there twice, is left out. Without a colon all are on the right.
    assert_eq!(Frame::read("icon,menu:appmenu,close,close", false), Frame { left: vec![Menu], right: vec![Close], has_edges: false });
    assert_eq!(Frame::read("close", false).right, [Close]);
    assert_eq!(Frame::read("", false), Frame::default());
    let at = |x, y| edge_name(edges_at(x, y, 400.0, 300.0, 4.0));
    assert_eq!([at(200.0, 1.0), at(200.0, 299.0), at(1.0, 150.0), at(399.0, 150.0)], ["n-resize", "s-resize", "w-resize", "e-resize"]);
    // Corners reach further along the edges, and the pointer may be a little outside.
    assert_eq!([at(-5.0, 8.0), at(395.0, -3.0), at(8.0, 303.0), at(399.0, 290.0)], ["nw-resize", "ne-resize", "sw-resize", "se-resize"]);
    assert_eq!([at(4.0, 4.0), at(200.0, 150.0), at(8.0, 8.0)], ["default"; 3]);
}

#[test]
fn smart_selection_knows_the_usual_things() {
    let rules = trigger::usual_rules();
    // A text, what is clicked in it, and what that selects by which rule.
    for (text, on, rule, wanted) in [
        ("see src/a.rt now", "a.rt", "Path", "src/a.rt"),
        ("in ~/Projects/x-y/ here", "Proj", "Path", "~/Projects/x-y/"),
        ("cat /etc/fstab", "fstab", "Path", "/etc/fstab"),
        ("at node_modules/@types/node+1", "types", "Path", "node_modules/@types/node+1"),
        ("std::rc::Rc<T>", "rc", "Name with colons", "std::rc::Rc"),
        ("import os.path.join, sys", "path", "Name with dots", "os.path.join"),
        (r#"say "a \"b\" c" now"#, "b", "Text in double quotes", r#""a \"b\" c""#),
        ("say 'one two' now", "two", "Text in single quotes", "'one two'"),
        ("mail joe.b+x@my-home.example.com.", "home", "Email address", "joe.b+x@my-home.example.com"),
        ("<mailto:joe@example.com>", "joe", "Mail link", "mailto:joe@example.com"),
        ("go to https://example.com/a?b=c.", "example", "Address", "https://example.com/a?b=c"),
        ("[x @selector(set:to:)]", "set", "Selector", "@selector(set:to:)"),
        ("commit 1a2b3c4d done", "2b3", "Git commit", "1a2b3c4d"),
        ("from 10.0.0.1:80 on", "0.0", "IP address", "10.0.0.1:80"),
        ("just some words", "some", "Word", "some"),
    ] {
        let letters: Vec<char> = text.chars().collect();
        let at = text.find(on).unwrap();
        let (index, found) = trigger::smart_match(&rules, &letters, at).unwrap_or_else(|| panic!("nothing in {text:?}"));
        let (start, end) = found[0].unwrap();
        assert_eq!((rules[index].name.as_str(), letters[start..end].iter().collect::<String>().as_str()), (rule, wanted), "in {text:?}");
    }
    // A long line of one kind of letter ends soon.
    let started = std::time::Instant::now();
    let long: Vec<char> = "a.".repeat(4000).chars().collect();
    trigger::smart_match(&rules, &long, 100);
    assert!(started.elapsed().as_secs() < 5, "{:?}", started.elapsed());
}
