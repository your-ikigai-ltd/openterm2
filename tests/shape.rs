// Tests of ligatures, text from right to left, and signs of several letters. tests/run.sh builds and runs them.
// With UCD set to a folder that has Unicode's own tests (BidiCharacterTest.txt, BidiTest.txt, GraphemeBreakTest.txt and
// emoji-test.txt), those run too.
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

use std::cell::RefCell;
use std::rc::Rc;

use screen::*;
use session::*;
use shape::*;

fn terminal(columns: usize, rows: usize) -> Session {
    let config = config::Config::read("", Vec::new());
    Session::new(1, (columns, rows, (8, 16)), 100, config.profiles[0].colors(true), 0.0)
}

fn after(columns: usize, rows: usize, text: &str) -> Session {
    let mut it = terminal(columns, rows);
    it.feed(text.as_bytes(), 0.0);
    it
}

fn line(row: &Row) -> String {
    let mut text = String::new();
    row.cells[..row.used()].iter().for_each(|cell| push_cell(&mut text, cell));
    text
}

/// A file with a font, if that is installed.
fn file(name: &str) -> Option<Vec<u8>> {
    let output = std::process::Command::new("fc-match").args(["-f", "%{family}\n%{file}", name]).output().unwrap();
    let text = String::from_utf8(output.stdout).unwrap();
    let (family, file) = text.split_once('\n').unwrap();
    if !family.contains(name) { eprintln!("{name} isn't installed, so it isn't tested"); return None; }
    std::fs::read(file).ok()
}

fn font(name: &str) -> Option<Rc<font::Font>> {
    Some(Rc::new(font::Font::parse(file(name)?).unwrap()))
}

/// A file of Unicode's tests, without its notes.
fn unicode(name: &str) -> Option<Vec<String>> {
    let text = std::fs::read_to_string(format!("{}/{name}", std::env::var("UCD").ok()?)).ok()?;
    Some(text.lines().map(|it| it.split('#').next().unwrap().trim().to_string()).filter(|it| !it.is_empty()).collect())
}

fn each(text: &str) -> Vec<(char, usize, u32)> {
    text.chars().enumerate().map(|(cell, it)| (it, cell, 1)).collect()
}

fn glyphs_of(signs: &[Sign]) -> Vec<u16> {
    signs.iter().map(|it| it.glyph).collect()
}

/// The numbers of random letters, the same ones each time.
struct Random(u64);
impl Random {
    fn next(&mut self, below: usize) -> usize {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        (self.0 % below as u64) as usize
    }
}

// ---- Ligatures ----

#[test]
fn ligatures() {
    for name in ["Fira Code", "JetBrainsMono Nerd Font"] {
        let Some(font) = font(name) else { continue };
        let mut shaper = Shaper::new(font.clone());
        let mut shape = |text: &str, want, chosen: &str| shaper.shape(&each(text), *b"latn", want, &read_chosen(chosen));
        for text in ["!=", "=>", "->", "===", "<!--", "www", ":=", "!==", "<=>", "a != b", "x->y"] {
            // Newer versions of this one have none for that.
            if text == "www" && name.starts_with("JetBrains") { continue; }
            let own: Vec<u16> = text.chars().map(|it| font.glyph(it)).collect();
            let signs = shape(text, Want::Ligatures, "");
            assert_ne!(glyphs_of(&signs), own, "{name} {text}");
            // Each cell keeps one glyph.
            assert_eq!(signs.iter().map(|it| it.cell).collect::<Vec<_>>(), (0..text.len()).collect::<Vec<_>>(), "{name} {text}");
            assert_eq!(glyphs_of(&shape(text, Want::Letters, "")), own, "{name} {text}");
        }
        for text in ["hello", "fn main() {", "a = b", "100%", "w", "-"] {
            assert_eq!(glyphs_of(&shape(text, Want::Ligatures, "")), text.chars().map(|it| font.glyph(it)).collect::<Vec<u16>>(), "{name} {text}");
        }
        assert_eq!(glyphs_of(&Shaper::new(font.clone()).shape(&each("!="), *b"latn", Want::Ligatures, &read_chosen("-calt"))), [font.glyph('!'), font.glyph('=')]);
        assert_ne!(glyphs_of(&Shaper::new(font.clone()).shape(&each("0"), *b"latn", Want::Letters, &read_chosen("zero"))), [font.glyph('0')]);
    }
    assert_eq!(read_chosen("ss01, -calt cv02=0 nonsense +zero"), [(*b"ss01", true), (*b"calt", false), (*b"cv02", false), (*b"zero", true)]);
}

/// The looks of a row in a font with ligatures.
fn looks(text: &str, extras: &draw::Extras) -> Option<Vec<u32>> {
    let config = config::Config::read("ligatures = yes", Vec::new());
    let style = &config.profiles[0].style;
    let it = after(40, 1, text);
    let mut glyphs = glyphs::Glyphs::new(Rc::new(RefCell::new(glyphs::Book::new("Fira Code"))), 13.0, 1.0, (1.0, 1.0));
    let mut picture = paint::Picture::new(1, 1);
    let label = draw::Label::load("");
    let mut canvas = draw::Canvas { on: &mut picture, glyphs: &mut glyphs, colors: &it.parser.colors, images: &[], style, extras: &[], under: None, label: &label };
    let row = it.screen.row(0);
    let order = order_of(row);
    canvas.shaped(row, order.as_ref(), extras).map(|it| it.iter().map(|it| (*it).min(2)).collect())
}

#[test]
fn ligatures_break_up() {
    if file("Fira Code").is_none() { return; }
    let shown = |text: &str, extras: draw::Extras| looks(text, &extras).map_or(String::new(), |it| it[..8].iter().map(|it| ['.', '_', '#'][*it as usize]).collect());
    let cursor = |at: usize, pointer| draw::Extras { cursor: Some((at, pointer)), ..Default::default() };
    let selected = |from, to| draw::Extras { selected: vec![(from, to)], ..Default::default() };
    // A ligature's last cell has the picture, and the others nothing.
    assert_eq!(shown("a === b", Default::default()), "..__#...");
    assert_eq!(shown("a hello b", Default::default()), "");
    for pointer in [draw::Pointer::Block, draw::Pointer::Bar, draw::Pointer::Hollow] {
        for at in 2..5 { assert_eq!(shown("a === b", cursor(at, pointer)), "........"); }
        for at in [1, 5] { assert_eq!(shown("a === b", cursor(at, pointer)), "..__#..."); }
    }
    assert_eq!(shown("a === b", selected(0, 3)), "........");
    assert_eq!(shown("a === b", selected(3, 9)), "........");
    assert_eq!(shown("a === b", selected(2, 5)), "..__#...");
    assert_eq!(shown("a =\x1b[31m==\x1b[0m b", Default::default()), "..._#...");
    assert_eq!(shown("a \x1b[31m===\x1b[0m b", Default::default()), "..__#...");
}

#[test]
fn letters_stay_on_the_grid() {
    if file("Fira Code").is_none() { return; }
    let draw = |text: &str, settings: &str, size: f32| {
        let config = config::Config::read(settings, Vec::new());
        let it = after(40, 1, text);
        let mut glyphs = glyphs::Glyphs::new(Rc::new(RefCell::new(glyphs::Book::new("Fira Code"))), size, 1.0, (1.0, 1.0));
        let (wide, tall) = (glyphs.wide, glyphs.tall);
        let mut picture = paint::Picture::new(40 * wide, tall);
        let label = draw::Label::load("");
        draw::Canvas { on: &mut picture, glyphs: &mut glyphs, colors: &it.parser.colors, images: &[], extras: &[], style: &config.profiles[0].style, under: None, label: &label }.row(0, 0, it.screen.row(0), &Default::default());
        // One list of pixels for each cell.
        (0..40).map(|cell| (0..tall).flat_map(|y| picture.pixels[y * 40 * wide + cell * wide..][..wide].to_vec()).collect::<Vec<u32>>()).collect::<Vec<_>>()
    };
    for size in [13.0, 26.0] {
        let (with, without) = (draw("let a === b != c;", "ligatures = yes", size), draw("let a === b != c;", "", size));
        for cell in 0..40 {
            let is_ligature = (6..9).contains(&cell) || (12..14).contains(&cell);
            assert_eq!(with[cell] == without[cell], !is_ligature, "cell {cell} at {size}");
        }
        assert_eq!(draw("plain text, nothing else", "ligatures = yes", size), draw("plain text, nothing else", "rtl = no", size));
    }
}

#[test]
fn another_font_for_other_letters() {
    let make = |family: &str, aside: &str, size: f32| {
        let mut glyphs = glyphs::Glyphs::new(Rc::new(RefCell::new(glyphs::Book::new(family).with_aside(aside))), 20.0, 1.0, (1.0, 1.0));
        glyphs.other_size = size;
        glyphs
    };
    let (mut plain, mut mixed, mut large) = (make("DejaVu Sans Mono", "", 20.0), make("DejaVu Sans Mono", "DejaVu Serif", 20.0), make("DejaVu Sans Mono", "DejaVu Serif", 24.0));
    if file("DejaVu Serif").is_none() { return; }
    for (letter, is_other) in [('i', false), ('é', true), ('ж', true), ('│', false), ('你', false)] {
        assert_eq!(plain.glyph(letter, '\0', 0).alpha != mixed.glyph(letter, '\0', 0).alpha, is_other, "{letter}");
    }
    assert!(large.glyph('i', '\0', 0).height == plain.glyph('i', '\0', 0).height && large.glyph('í', '\0', 0).height > mixed.glyph('í', '\0', 0).height);
    // One that isn't there changes nothing.
    assert!(make("DejaVu Sans Mono", "No Such Font", 24.0).glyph('é', '\0', 0).alpha == plain.glyph('é', '\0', 0).alpha);
}

// ---- From right to left ----

#[test]
fn orders_letters() {
    let show = |text: &str, is_rtl| {
        let letters: Vec<char> = text.chars().collect();
        order(&letters, is_rtl).map(|it| {
            assert!((0..letters.len()).all(|at| it.visual[it.logical[at]] == at));
            it.logical.iter().map(|at| if it.levels[*at] & 1 == 1 { mirror(letters[*at]) } else { letters[*at] }).collect::<String>()
        })
    };
    assert_eq!(show("nothing here, 123 (ok) 你好 é", None), None);
    // Capitals would be from right to left in the standard's examples.
    assert_eq!(show("car means אבג.", None).unwrap(), "car means גבא.");
    assert_eq!(show("אבג means car.", None).unwrap(), ".means car גבא");
    assert_eq!(show("אבג means car.", Some(false)).unwrap(), "גבא means car.");
    assert_eq!(show("he said “\u{2067}אבג means car.\u{2069}”", None).unwrap(), "he said “\u{2067}.means car גבא\u{2069}”");
    assert_eq!(show("אב(גד)ה 12.5 וז", None).unwrap(), "זו 12.5 ה(דג)בא");
    assert_eq!(show("a(ב)c", None).unwrap(), "a(ב)c");
    assert_eq!(show("ab", Some(true)).unwrap(), "ab");
    assert_eq!(show("ab!", Some(true)).unwrap(), "!ab");
    assert_eq!((mirror('('), mirror('»'), mirror('a')), (')', '«', 'a'));
}

#[test]
fn orders_rows() {
    let show = |text: &str| {
        let it = after(24, 1, text);
        let row = it.screen.row(0);
        order_of(row).map(|order| {
            let text: String = order.logical.iter().map(|at| if row.cells[*at].flags & TAIL != 0 { '~' } else { row.cells[*at].letter }).collect();
            String::from(text.trim_end())
        })
    };
    assert_eq!(show("ls -l file.txt"), None);
    assert_eq!(show("你好 \u{2502} ok"), None);
    // A row starts on the left, and frames keep columns apart.
    assert_eq!(show("אב גד.").unwrap(), "דג בא.");
    assert_eq!(show("│אב│גד│").unwrap(), "│בא│דג│");
    assert_eq!(show("אב 你 גד").unwrap(), "בא 你~ דג");
    // A wide letter in the middle of others keeps its halves in order.
    assert_eq!(show("א😀ב").unwrap(), "ב😀~א");
    assert_eq!(show("אְֱב").unwrap(), "בא");
    // Columns of the pointer, and the half that comes later in the text.
    let it = after(24, 1, "x אבג");
    assert_eq!((0..7).map(|at| logical(it.screen.row(0), at, false)).collect::<Vec<_>>(), [(0, false), (1, false), (4, true), (3, true), (2, true), (5, false), (6, false)]);
}

#[test]
fn follows_unicodes_bidi_tests() {
    let numbers = |text: &str| -> Vec<Option<u8>> { text.split_whitespace().map(|it| it.parse().ok()).collect() };
    let places = |text: &str| -> Vec<usize> { text.split_whitespace().map(|it| it.parse().unwrap()).collect() };
    let check = |letters: &[char], is_rtl, base: Option<u8>, wanted: &[Option<u8>], visual: &[usize], about: &str| {
        let (own, found) = levels(letters, is_rtl);
        assert!(base.map_or(true, |it| it == own), "{about}");
        // The algorithm takes some letters away, and says nothing of those.
        let kept: Vec<usize> = (0..letters.len()).filter(|at| wanted[*at].is_some()).collect();
        assert!(kept.iter().all(|at| wanted[*at] == Some(found[*at])), "{about}: {found:?}");
        let order: Vec<usize> = reorder(&kept.iter().map(|at| found[*at]).collect::<Vec<u8>>()).iter().map(|it| kept[*it]).collect();
        assert_eq!(order, visual, "{about}");
        // What is taken away doesn't move the others.
        let whole: Vec<usize> = reorder(&found).into_iter().filter(|it| wanted[*it].is_some()).collect();
        assert_eq!(whole, visual, "{about}");
    };
    let way = |text: &str| match text { "0" => Some(false), "1" => Some(true), _ => None };
    if let Some(lines) = unicode("BidiCharacterTest.txt") {
        for text in lines.iter() {
            let fields: Vec<&str> = text.split(';').collect();
            let letters: Vec<char> = fields[0].split(' ').map(|it| char::from_u32(u32::from_str_radix(it, 16).unwrap()).unwrap()).collect();
            check(&letters, way(fields[1]), fields[2].parse().ok(), &numbers(fields[3]), &places(fields[4]), text);
        }
        assert!(lines.len() > 90_000);
    }
    if let Some(lines) = unicode("BidiTest.txt") {
        // A letter of each class.
        let letter = |class: &str| match class {
            "L" => 'a', "R" => 'א', "AL" => 'م', "EN" => '1', "ES" => '+', "ET" => '$', "AN" => '٣', "CS" => ',', "NSM" => '\u{301}', "BN" => '\u{ad}',
            "B" => '\u{2029}', "S" => '\t', "WS" => ' ', "ON" => '!', "LRE" => '\u{202a}', "LRO" => '\u{202d}', "RLE" => '\u{202b}', "RLO" => '\u{202e}',
            "PDF" => '\u{202c}', "LRI" => '\u{2066}', "RLI" => '\u{2067}', "FSI" => '\u{2068}', "PDI" => '\u{2069}', _ => panic!("{class}"),
        };
        let (mut wanted, mut visual, mut count) = (Vec::new(), Vec::new(), 0);
        for text in lines.iter() {
            if let Some(rest) = text.strip_prefix("@Levels:") {
                wanted = numbers(rest);
            } else if let Some(rest) = text.strip_prefix("@Reorder:") {
                visual = places(rest);
            } else if let Some((classes, ways)) = text.split_once(';') {
                let letters: Vec<char> = classes.split_whitespace().map(letter).collect();
                let ways: u8 = ways.trim().parse().unwrap();
                for (bit, is_rtl) in [(1, None), (2, Some(false)), (4, Some(true))] {
                    if ways & bit != 0 { check(&letters, is_rtl, None, &wanted, &visual, text); count += 1; }
                }
            }
        }
        assert!(count > 700_000);
    }
}

#[test]
fn joins_letters() {
    let word = |text: &str| -> Vec<Vec<char>> {
        let mut cells: Vec<Vec<char>> = Vec::new();
        for it in text.chars() { if width_of(it) == 0 { cells.last_mut().unwrap().push(it) } else { cells.push(vec![it]) } }
        cells
    };
    let show = |text: &str| forms_of(&word(text)).iter().map(|it| match it { (false, false) => 'o', (true, false) => 'f', (true, true) => 'm', (false, true) => 'i' }).collect::<String>();
    assert_eq!(show("محمد"), "immf");
    assert_eq!(show("دار"), "ooo");
    assert_eq!(show("سَلام"), "imfo");
    assert_eq!(show("ءب"), "oo");
    // Letters that show nothing part others or join them.
    assert_eq!(show("می\u{200c}خ"), "ifo");
    assert_eq!(show("ه\u{200d}"), "i");
    for name in ["Noto Sans Arabic", "DejaVu Sans"] {
        let Some(font) = font(name) else { continue };
        let mut shaper = Shaper::new(font.clone());
        let mut shape = |text: &str, forms: &[u32], want| {
            let text: Vec<(char, usize, u32)> = text.chars().enumerate().map(|(at, it)| (it, at, forms[at])).collect();
            shaper.shape(&text, *b"arab", want, &Vec::new())
        };
        // Alone, at the start, between and at the end.
        let all: Vec<Vec<u16>> = [2, 16, 8, 4].iter().map(|form| glyphs_of(&shape("ع", &[*form], Want::Joined))).collect();
        for one in 0..4 { for other in 0..one { assert_ne!(all[one], all[other], "{name}"); } }
        let alef = |signs: Vec<Sign>| signs.iter().filter(|it| !it.is_mark).count();
        assert_eq!(alef(shape("لا", &[16, 4], Want::Joined)), 1, "{name}");
        assert_eq!(alef(shape("لا", &[16, 4], Want::Apart)), 2, "{name}");
        // Marks have places on their letters, and not on top of each other.
        let signs = shape("سُّ", &[2, 1, 1], Want::Joined);
        assert!(signs.iter().skip(1).all(|it| it.is_mark && it.is_placed), "{name} {signs:?}");
    }
}

// ---- Signs of several letters ----

#[test]
fn signs_in_cells() {
    assert_eq!(std::mem::size_of::<Cell>(), 20);
    // The text, how many cells it takes, and with mode 2027.
    let all = [
        ("👩\u{200d}💻", 2, 2), ("👨\u{200d}👩\u{200d}👧\u{200d}👦", 2, 2), ("🏳\u{fe0f}\u{200d}🌈", 2, 2), ("🏴\u{200d}\u{2620}\u{fe0f}", 2, 2), ("❤\u{fe0f}\u{200d}🔥", 2, 2),
        ("👍🏽", 2, 2), ("☝🏿", 2, 2), ("👩🏽\u{200d}❤\u{fe0f}\u{200d}💋\u{200d}👨🏻", 2, 2), ("🇫🇷", 2, 2), ("🇫🇷🇩🇪", 4, 4), ("🇫", 1, 1), ("🇫🇷🇩", 3, 3),
        ("🏴\u{e0067}\u{e0062}\u{e0073}\u{e0063}\u{e0074}\u{e007f}", 2, 2), ("1\u{fe0f}\u{20e3}", 1, 2), ("❤\u{fe0f}", 1, 2), ("❤", 1, 1), ("⌚\u{fe0e}", 2, 2), ("a\u{fe0f}", 1, 1),
        ("é", 1, 1), ("x\u{301}\u{302}\u{323}", 1, 1), ("\u{1112}\u{1161}\u{11ab}", 2, 2), ("a🏽", 3, 2), ("a\u{200d}💻", 3, 3), ("👩💻", 4, 4), ("क्ष", 2, 1), ("कि", 1 + 1, 1), ("你好", 4, 4),
    ];
    for (text, without, with) in all {
        for (mode, wanted) in [("", without), ("\x1b[?2027h", with)] {
            let it = after(12, 2, &format!("{mode}{text}|"));
            assert_eq!(it.screen.cursor.x, wanted + 1, "{mode:?} {text}");
            assert_eq!(line(it.screen.row(0)), format!("{text}|"));
            let cells = &it.screen.row(0).cells;
            assert!((0..12).all(|at| (cells[at].flags & WIDE != 0) == cells.get(at + 1).map_or(false, |it| it.flags & TAIL != 0)), "{text}");
            // The same text has the same cells.
            assert!(it.screen.row(0) == after(12, 2, &format!("{mode}{text}|")).screen.row(0));
        }
    }
    let ask = |text: &str| { let mut it = terminal(9, 2); it.parser.read(text.as_bytes(), &mut it.screen); String::from_utf8(it.screen.replies.clone()).unwrap() };
    assert_eq!(ask("\x1b[?2027$p\x1b[?2027h\x1b[?2027$p"), "\x1b[?2027;2$y\x1b[?2027;1$y");
}

#[test]
fn signs_at_the_edge() {
    // One that becomes wide in the last column goes to the next line, and one that was wide is there already.
    let it = after(4, 3, "abc🇫🇷x");
    assert_eq!((line(it.screen.row(0)), line(it.screen.row(1)), it.screen.cursor.x), ("abc".into(), "🇫🇷x".into(), 3));
    assert_eq!(it.screen.row(0).wraps, true);
    let it = after(4, 3, "ab👩\u{200d}💻x");
    assert_eq!((line(it.screen.row(0)), line(it.screen.row(1))), ("ab👩\u{200d}💻".into(), "x".into()));
    let it = after(4, 3, "abc👩\u{200d}💻x");
    assert_eq!((line(it.screen.row(0)), line(it.screen.row(1))), ("abc".into(), "👩\u{200d}💻x".into()));
    // Without wrapping it stays where it is.
    let it = after(4, 3, "\x1b[?7labc🇫🇷");
    assert_eq!((line(it.screen.row(0)), it.screen.cursor.y), ("abc🇫🇷".into(), 0));
    // What was written after it moves or goes.
    assert_eq!(line(after(9, 1, "abcdef\x1b[1;2H🇫🇷").screen.row(0)), "a🇫🇷def");
    assert_eq!(line(after(9, 1, "abcdef\x1b[1;2H\x1b[4h🇫🇷").screen.row(0)), "a🇫🇷bcdef");
    assert_eq!(line(after(9, 1, "a你bc\x1b[1;2H🇫🇷").screen.row(0)), "a🇫🇷bc");
    assert_eq!(line(after(9, 1, "a你bc\x1b[1;1H🇫🇷").screen.row(0)), "🇫🇷 bc");
    // An accent without a letter before it goes nowhere.
    assert_eq!(line(after(4, 2, "\u{301}a\r\n\u{200d}💻").screen.row(0)), "a");
}

#[test]
fn finds_and_copies_signs() {
    let mut it = after(20, 2, "me 👩\u{200d}💻 and 👩 你x e\u{301}\u{323}!");
    let mut find = |query: &str| { it.search(query); it.search.as_ref().unwrap().matches.iter().map(|it| (it.0.1, it.1.1 - it.0.1)).collect::<Vec<_>>() };
    assert_eq!(find("👩\u{200d}💻"), [(3, 2)]);
    assert_eq!(find("👩"), [(3, 2), (10, 2)]);
    assert_eq!(find("你x"), [(13, 3)]);
    assert_eq!((find("e\u{301}\u{323}!"), find("e!"), find("e\u{301}!")), (vec![(17, 2)], vec![(17, 2)], vec![]));
    it.selection = Some(Selection::new(Grain::Letters, (0, 0), (0, 20)));
    assert_eq!(it.selected_text().unwrap(), "me 👩\u{200d}💻 and 👩 你x e\u{301}\u{323}!");
}

#[test]
fn follows_unicodes_sign_tests() {
    let Some(lines) = unicode("GraphemeBreakTest.txt") else { return };
    for text in lines.iter() {
        let mut before: Vec<char> = Vec::new();
        let mut is_joined = false;
        for word in text.split_whitespace() {
            match word {
                "×" => is_joined = true,
                "÷" => is_joined = false,
                code => {
                    let next = char::from_u32(u32::from_str_radix(code, 16).unwrap()).unwrap();
                    assert_eq!(is_same_sign(&before, next), is_joined, "{text} at {code}");
                    if !is_joined { before.clear(); }
                    before.push(next);
                }
            }
        }
    }
    assert!(lines.len() > 700);
}

#[test]
fn emoji_of_several_letters() {
    if file("Noto Color Emoji").is_none() { return; }
    let mut glyphs = glyphs::Glyphs::new(Rc::new(RefCell::new(glyphs::Book::new("DejaVu Sans Mono"))), 13.0, 1.0, (1.0, 1.0));
    let mut draw = |text: &str| {
        let it = after(8, 1, text);
        let cell = it.screen.row(0).cells[0];
        glyphs.glyph(cell.letter, cell.accent, glyphs::PAIR)
    };
    let mut seen: Vec<Vec<u32>> = Vec::new();
    for text in ["👩", "💻", "👩\u{200d}💻", "👨\u{200d}👩\u{200d}👧\u{200d}👦", "🏳\u{fe0f}\u{200d}🌈", "🏳\u{fe0f}", "👍", "👍🏽", "👍🏿", "🇫🇷", "🇩🇪", "1\u{fe0f}\u{20e3}", "2\u{fe0f}\u{20e3}", "❤\u{fe0f}\u{200d}🔥", "❤\u{fe0f}"] {
        let glyph = draw(text);
        assert!(!glyph.pixels.is_empty(), "{text}");
        assert!(!seen.contains(&glyph.pixels), "{text} looks like another one");
        seen.push(glyph.pixels.clone());
    }
    // Two that aren't one sign show the first one.
    assert!(draw("🎈\u{200d}🎈").pixels == draw("🎈").pixels);
    // As text it has no colours.
    assert!(draw("⌚\u{fe0e}").pixels.is_empty() && !draw("⌚").pixels.is_empty());
    let Some(lines) = unicode("emoji-test.txt") else { return };
    let emoji = glyphs.book.borrow_mut().emoji().unwrap();
    let mut shaper = Shaper::new(emoji.font.clone());
    let (mut count, mut lacks) = (0, 0);
    for text in lines.iter().filter(|it| it.ends_with("fully-qualified")) {
        let letters: String = text.split(';').next().unwrap().split_whitespace().map(|it| char::from_u32(u32::from_str_radix(it, 16).unwrap()).unwrap()).collect();
        let signs = shaper.shape(&each(&letters.replace('\u{fe0f}', "")), *b"DFLT", Want::Letters, &Vec::new());
        count += 1;
        if signs.len() != 1 || signs[0].glyph == 0 { lacks += 1; }
        // Each of them takes two cells in one way or the other, apart from those that are newer than widths.rt.
        let first = letters.chars().next().unwrap();
        if letters.chars().nth(1).map_or(true, is_silent_or_tone) && width_of(first) == 1 && !letters.contains('\u{fe0f}') && is_newer(first) { continue; }
        let it = after(8, 1, &format!("\x1b[?2027h{letters}"));
        assert_eq!((it.screen.cursor.x, line(it.screen.row(0))), (2, letters));
    }
    println!("{lacks} of {count} emoji aren't in the font");
    assert!(count > 3500 && lacks * 20 < count);
}

fn is_silent_or_tone(letter: char) -> bool {
    width_of(letter) == 0 || ('\u{1f3fb}'..='\u{1f3ff}').contains(&letter)
}

fn is_newer(letter: char) -> bool {
    ('\u{1f6d8}'..='\u{1faff}').contains(&letter)
}

#[test]
fn several_accents() {
    let mut glyphs = glyphs::Glyphs::new(Rc::new(RefCell::new(glyphs::Book::new("DejaVu Sans Mono"))), 26.0, 1.0, (1.0, 1.0));
    let mut draw = |text: &str| { let cell = after(8, 1, text).screen.row(0).cells[0]; glyphs.glyph(cell.letter, cell.accent, 0) };
    let (plain, one, two, below) = (draw("x"), draw("x\u{301}"), draw("x\u{301}\u{302}"), draw("x\u{301}\u{302}\u{323}"));
    assert!(plain.top > one.top && one.top > two.top, "{} {} {}", plain.top, one.top, two.top);
    assert!(below.top + below.height as i32 > two.top + two.height as i32);
    // A letter with an accent is the same whichever way it was written, and so is a syllable of Korean.
    assert!(draw("e\u{301}").alpha == draw("é").alpha);
    assert!(draw("\u{1112}\u{1161}\u{11ab}").alpha == draw("한").alpha);
}

// ---- Bad input ----

#[test]
fn random_letters_are_harmless() {
    let label = draw::Label::load("");
    let mut random = Random(0x1234_5678_9abc);
    let some: Vec<char> = "!=<>-|:+*/w =>()[]{}אבגדمحمدلالله٣٤😀👩💻🇫🇷🏽🏴你한aé│─█\u{200d}\u{200c}\u{fe0f}\u{fe0e}\u{20e3}\u{301}\u{302}\u{323}\u{651}\u{64e}\u{202e}\u{202b}\u{202c}\u{2067}\u{2068}\u{2069}\u{e0067}\u{e007f}\u{1112}\u{1161}\u{11ab}\u{94d}\u{915}\u{93f}\u{600}".chars().collect();
    let config = config::Config::read("ligatures = yes\nfont_features = ss01 zero", Vec::new());
    let mut glyphs = glyphs::Glyphs::new(Rc::new(RefCell::new(glyphs::Book::new("Fira Code").with_aside("DejaVu Sans"))), 9.0, 1.0, (1.0, 1.0));
    glyphs.shapes = Shapes::new(read_chosen("ss01 zero"));
    let mut picture = paint::Picture::new(20 * glyphs.wide, glyphs.tall);
    for round in 0..1500 {
        let mut it = terminal(2 + random.next(19), 1 + random.next(3));
        let mut text = String::from(if round % 2 == 0 { "\x1b[?2027h" } else { "" });
        for _ in 0..random.next(80) {
            match random.next(40) {
                0 => text.push_str(&format!("\x1b[1;{}H", random.next(20))),
                1 => text.push_str(["\x1b[4h", "\x1b[4l", "\x1b[?7l", "\x1b[?7h", "\x1b[31m", "\x1b[7m", "\x1b[0;1m", "\x1b[P", "\x1b[@", "\x1b[X"][random.next(10)]),
                // One of every kind of letter, but only from time to time, since looking for its font takes long.
                2 if round % 100 == 0 => text.extend(char::from_u32(random.next(0x110000) as u32)),
                _ => text.push(some[random.next(some.len())]),
            }
        }
        it.feed(text.as_bytes(), 0.0);
        it.resize((2 + random.next(19), 2, (8, 16)));
        for y in 0..it.screen.rows {
            let row = it.screen.row(y);
            for (at, cell) in row.cells.iter().enumerate() {
                assert_eq!(cell.flags & WIDE != 0, row.cells.get(at + 1).map_or(false, |it| it.flags & TAIL != 0), "{text:?}");
            }
            let columns = row.cells.len();
            let extras = draw::Extras { cursor: Some((random.next(columns), draw::Pointer::Block)), selected: vec![(random.next(columns), random.next(columns + 1))], ..Default::default() };
            draw::Canvas { on: &mut picture, glyphs: &mut glyphs, colors: &it.parser.colors, images: &[], extras: &[], style: &config.profiles[0].style, under: None, label: &label }.row(0, 0, row, &extras);
            logical(row, random.next(columns), true);
        }
        it.search("👩\u{200d}💻");
    }
    for _ in 0..20_000 {
        let letters: Vec<char> = (0..random.next(30)).map(|_| some[random.next(some.len())]).collect();
        for is_rtl in [None, Some(false), Some(true)] {
            if let Some(order) = order(&letters, is_rtl) {
                assert!((0..letters.len()).all(|at| order.logical[order.visual[at]] == at));
            }
        }
    }
    // Deep brackets and isolates, and long lines.
    for letter in ['(', '\u{2067}', '\u{202b}', '\u{301}', ')', '\u{2069}'] {
        let letters: Vec<char> = std::iter::once('א').chain(std::iter::repeat(letter).take(5000)).collect();
        assert_eq!(order(&letters, None).unwrap().logical.len(), 5001);
    }
}

#[test]
fn damaged_fonts_are_harmless() {
    let mut random = Random(0xfeed_beef);
    for (name, script, text) in [("Fira Code", b"latn", "a != b === <!-- www => 0xFF e\u{301}\u{302}"), ("Noto Sans Arabic", b"arab", "السَّلَامُ عَلَيْكُمْ"), ("Noto Color Emoji", b"DFLT", "👩🏽\u{200d}❤\u{200d}💋🇫🇷")] {
        let Some(data) = file(name) else { continue };
        let place = |tag: &[u8]| (0..40).map(|it| 12 + it * 16).find(|at| &data[*at..at + 4] == tag).map(|at| {
            let number = |at: usize| u32::from_be_bytes(data[at..at + 4].try_into().unwrap()) as usize;
            (number(at + 8), number(at + 12))
        });
        let tables: Vec<(usize, usize)> = [&b"GSUB"[..], b"GPOS", b"GDEF"].iter().filter_map(|it| place(it)).collect();
        for _ in 0..if name == "Noto Color Emoji" { 10 } else { 120 } {
            let mut bad = data.clone();
            for _ in 0..1 + random.next(60) {
                let (start, length) = tables[random.next(tables.len())];
                // Mostly the start of a table, where the lists of all else are.
                let at = start + if random.next(2) == 0 { random.next(length) } else { random.next(length.min(4000)) };
                bad[at] = random.next(256) as u8;
            }
            let Some(font) = font::Font::parse(bad) else { continue };
            let mut shaper = Shaper::new(Rc::new(font));
            for want in [Want::Ligatures, Want::Joined, Want::Apart, Want::Letters] {
                let letters: Vec<(char, usize, u32)> = text.chars().enumerate().map(|(at, it)| (it, at, [1, 2, 4, 8, 16][at % 5])).collect();
                shaper.shape(&letters, *script, want, &Vec::new());
            }
        }
    }
}
