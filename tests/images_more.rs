// Tests of the image formats, sixel and kitty's graphics. tests/images_more.sh builds and runs them.
#![allow(dead_code)]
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

use image::Frames;
use kitty::{Action, Area, Piece, Placement, Store};
use std::alloc::{GlobalAlloc, Layout, System};
use std::cell::Cell;
use std::path::PathBuf;
use std::rc::Rc;
use std::time::Instant;

// ---- Memory ----

/// Counts how much memory a thread uses, and the most that it did.
struct Counting;

thread_local! {
    static USED: Cell<isize> = const { Cell::new(0) };
    static MOST: Cell<isize> = const { Cell::new(0) };
}

fn count(size: isize) {
    USED.with(|used| {
        used.set(used.get() + size);
        MOST.with(|most| most.set(most.get().max(used.get())));
    });
}

unsafe impl GlobalAlloc for Counting {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        count(layout.size() as isize);
        unsafe { System.alloc(layout) }
    }

    unsafe fn alloc_zeroed(&self, layout: Layout) -> *mut u8 {
        count(layout.size() as isize);
        unsafe { System.alloc_zeroed(layout) }
    }

    unsafe fn dealloc(&self, at: *mut u8, layout: Layout) {
        count(-(layout.size() as isize));
        unsafe { System.dealloc(at, layout) }
    }

    unsafe fn realloc(&self, at: *mut u8, layout: Layout, size: usize) -> *mut u8 {
        // Both can be there while the data moves.
        count(size as isize);
        count(-(layout.size() as isize));
        unsafe { System.realloc(at, layout, size) }
    }
}

#[global_allocator]
static HEAP: Counting = Counting;

// ---- Pictures from tests/images_more.py ----

fn folder() -> String {
    std::env::var("IMAGES").unwrap_or(String::from("build/more"))
}

fn files() -> Vec<PathBuf> {
    let all = std::fs::read_dir(folder()).expect("run tests/images_more.py first").map(|it| it.unwrap().path());
    let mut all: Vec<PathBuf> = all.filter(|it| it.extension().unwrap() != "want").collect();
    all.sort();
    assert!(all.len() > 500);
    all
}

/// A sixel image's file has the numbers and the `q` too.
fn read(path: &std::path::Path, data: &[u8]) -> Option<Frames> {
    if path.extension().unwrap() != "six" {
        return image::decode_any(data);
    }
    let start = data.iter().position(|byte| *byte == b'q')?;
    let numbers: Vec<u32> = String::from_utf8_lossy(&data[..start]).split(';').map(|it| it.parse().unwrap_or(0)).collect();
    sixel::decode(&numbers, &data[start + 1..], 0xff102030).map(Frames::still)
}

/// Calls something for each file, on all processors.
fn each_file(work: impl Fn(usize, &PathBuf) + Sync) {
    let (files, next) = (files(), std::sync::atomic::AtomicUsize::new(0));
    std::thread::scope(|scope| {
        for _ in 0..std::thread::available_parallelism().map_or(4, |it| it.get()) {
            scope.spawn(|| {
                loop {
                    let index = next.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
                    let Some(path) = files.get(index) else {
                        break;
                    };
                    work(index, path);
                }
            });
        }
    });
}

#[test]
fn looks_like_in_pillow() {
    const ANY: u32 = u32::MAX;
    let wrong = std::sync::Mutex::new(Vec::new());
    each_file(|_, path| {
        let name = path.file_name().unwrap().to_string_lossy().into_owned();
        let want = std::fs::read(format!("{}/{name}.want", folder())).unwrap();
        let want: Vec<u32> = want.chunks_exact(4).map(|it| u32::from_le_bytes(it.try_into().unwrap())).collect();
        let [width, height, count, loops, mean, most, ref rest @ ..] = want[..] else { panic!() };
        let say = |text: String| wrong.lock().unwrap().push(format!("{name}: {text}"));
        let Some(it) = read(path, &std::fs::read(path).unwrap()) else {
            return say(String::from("can't be read"));
        };
        if (it.width, it.height, it.frames.len()) != (width as usize, height as usize, count as usize) {
            let own = format!("{} x {} with {}", it.width, it.height, it.frames.len());
            return say(format!("is {own} frames, not {width} x {height} with {count}"));
        }
        if loops != ANY && it.loops != loops {
            say(format!("plays {} times, not {loops}", it.loops));
        }
        let size = it.width * it.height;
        for (index, ((time, pixels), want)) in it.frames.iter().zip(rest.chunks_exact(size + 1)).enumerate() {
            if want[0] != ANY && *time != want[0] {
                say(format!("frame {index} shows for {time}, not {}", want[0]));
            }
            let (mut sum, mut largest) = (0u64, 0);
            for (a, b) in pixels.iter().zip(want[1..].iter()) {
                for shift in [0, 8, 16, 24] {
                    let off = (a >> shift & 255).abs_diff(b >> shift & 255);
                    (sum, largest) = (sum + off as u64, largest.max(off));
                }
            }
            let own = sum as f64 * 100.0 / size as f64 / 3.0;
            if largest > most || own > mean as f64 {
                say(format!("frame {index} differs by {:.2} on average and {largest} at most", own / 100.0));
            }
        }
    });
    let mut wrong = wrong.into_inner().unwrap();
    wrong.sort();
    assert!(wrong.is_empty(), "{}", wrong.join("\n"));
}

struct Random(u64);

impl Random {
    fn next(&mut self, below: usize) -> usize {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        (self.0 >> 11) as usize % below.max(1)
    }

    fn damage(&mut self, data: &[u8]) -> Vec<u8> {
        let mut bad = data.to_vec();
        // Most of what can go wrong is said at the start.
        let near = [bad.len(), 40, 300][self.next(3)].min(bad.len());
        match self.next(7) {
            0 => bad.truncate(self.next(data.len())),
            1 | 2 => {
                for _ in 0..=self.next(6) {
                    let at = self.next(near);
                    bad[at] = self.next(256) as u8;
                }
            }
            3 => {
                let at = self.next(near);
                bad[at] ^= 1 << self.next(8);
            }
            4 => {
                let (from, size) = (self.next(near), self.next(50));
                let value = [0, 0xff, 0x55][self.next(3)];
                bad.iter_mut().skip(from).take(size).for_each(|it| *it = value);
            }
            5 => {
                let from = self.next(near);
                let size = self.next(100).min(bad.len() - from);
                bad.drain(from..from + size);
            }
            _ => {
                let from = self.next(near);
                let part = bad[from..(from + 1 + self.next(200)).min(bad.len())].to_vec();
                let at = self.next(bad.len());
                bad.splice(at..at, part);
            }
        }
        bad
    }
}

#[test]
fn survives_damage() {
    let times: usize = std::env::var("TIMES").ok().and_then(|it| it.parse().ok()).unwrap_or(200);
    let worst = std::sync::Mutex::new((0, String::new(), 0.0, String::new(), 0, 0));
    each_file(|index, path| {
        let data = std::fs::read(path).unwrap();
        let mut random = Random(0x9e3779b97f4a7c15 ^ (index as u64 + 1) << 20);
        for _ in 0..times {
            let bad = random.damage(&data);
            let start = Instant::now();
            let before = USED.get();
            MOST.set(before);
            // What was going on is only known if a panic says so.
            let result = std::panic::catch_unwind(|| read(path, &bad)).unwrap_or_else(|_| {
                std::fs::write("build/bad-image", &bad).unwrap();
                panic!("{path:?} damaged, in build/bad-image");
            });
            let (memory, time) = ((MOST.get() - before) >> 20, start.elapsed().as_secs_f64());
            if let Some(it) = &result {
                assert!(it.width > 0 && it.height > 0 && !it.frames.is_empty());
                assert!(it.frames.iter().all(|frame| frame.1.len() == it.width * it.height));
            }
            let mut worst = worst.lock().unwrap();
            if memory > worst.0 {
                (worst.0, worst.1) = (memory, format!("{path:?}"));
            }
            if time > worst.2 {
                (worst.2, worst.3) = (time, format!("{path:?}"));
            }
            worst.4 += 1;
            worst.5 += result.is_some() as usize;
        }
    });
    let worst = worst.into_inner().unwrap();
    println!("{} damaged images, of which {} could be read.", worst.4, worst.5);
    println!("Most memory: {} MB for {}. Longest: {:.2} s for {}.", worst.0, worst.1, worst.2, worst.3);
    assert!(worst.0 < 600 && worst.2 < 10.0);
}

#[test]
fn tells_formats_apart() {
    let starts = ["\x7fELF", "x", "GIF89a", "GIF8", "RIFF1234WEBP", "BM", "\0\0\x01\0", "\0\0\x01\0\x7f\x7f", "%PDF-1.4", ""];
    assert!(starts.iter().all(|it| image::decode_any(it.as_bytes()).is_none()));
    assert!(image::decode_any(b"\x89PNG").is_none() && image::decode_any(b"\xff\xd8").is_none());
    // An image that says it is much larger than its data could be.
    let mut gif = b"GIF89a\xff\xff\xff\xff\0\0\0,\0\0\0\0\xff\xff\xff\xff\0\x02\x02\x44\x01\0;".to_vec();
    assert!(image::decode_any(&gif).is_none());
    (gif[6], gif[7], gif[8], gif[9]) = (2, 0, 1, 0);
    assert!(image::decode_any(&gif).is_none());
}

#[test]
fn shows_cut_images() {
    // What is there of a cut image is shown, in the formats that go from top to bottom.
    for (name, same) in [("quality-95-False.jpg", 30), ("noise.gif", 60), ("moving-0.gif", 60)] {
        let data = std::fs::read(format!("{}/{name}", folder())).unwrap();
        let (whole, cut) = (image::decode_any(&data).unwrap(), image::decode_any(&data[..data.len() / 2]).unwrap());
        assert_eq!((cut.width, cut.height), (whole.width, whole.height), "{name}");
        assert_eq!(cut.frames[0].1[..same * cut.width], whole.frames[0].1[..same * cut.width], "{name}");
        assert!(cut.frames.len() == 1 || cut.frames.len() < whole.frames.len());
    }
}

#[test]
fn draws_over() {
    assert_eq!(image::over(0xff123456, 0xffffffff), 0xff123456);
    assert_eq!(image::over(0, 0x80402010), 0x80402010);
    for (above, below) in [(0x80800000u32, 0xff00ff00u32), (0x01010101, 0xffffffff), (0x7f102030, 0x90807060), (0xfe000000, 0x01010101)] {
        let rest = 255 - (above >> 24);
        let part = |shift: u32| ((above >> shift & 255) + ((below >> shift & 255) * rest + 127) / 255) << shift;
        assert_eq!(image::over(above, below), part(0) | part(8) | part(16) | part(24));
    }
}

/// `LARGE` is a file to measure: `LARGE=photo.jpg images-more --ignored --nocapture`
#[test]
#[ignore]
fn is_fast() {
    for path in std::env::var("LARGE").unwrap().split(':') {
        let data = std::fs::read(path).unwrap();
        let mut times = Vec::new();
        let mut size = (0, 0);
        for _ in 0..7 {
            let start = Instant::now();
            let it = image::decode_any(&data).unwrap();
            times.push(start.elapsed().as_secs_f64() * 1000.0);
            size = (it.width, it.height);
        }
        times.sort_by(f64::total_cmp);
        println!("{path}: {} x {}, {:.0} KB, {:.0} ms, at best {:.0} ms", size.0, size.1, data.len() as f64 / 1024.0, times[3], times[0]);
    }
}

// ---- Sixel ----

fn sixel(numbers: &[u32], text: &str) -> (usize, usize, Vec<u32>) {
    sixel::decode(numbers, text.as_bytes(), 0xff010203).unwrap()
}

#[test]
fn reads_sixel() {
    const RED: u32 = 0xffff0000;
    const BACK: u32 = 0xff010203;
    let square = &[7, 1][..];
    // `~` is all six pixels, and `@` the first one.
    assert_eq!(sixel(square, "#1;2;100;0;0~"), (1, 6, vec![RED; 6]));
    assert_eq!(sixel(square, "#1;2;100;0;0!3@"), (3, 1, vec![RED; 3]));
    assert_eq!(sixel(square, "#1;2;100;0;0@?@"), (3, 1, vec![RED, 0, RED]));
    assert_eq!(sixel(&[7, 0], "#1;2;100;0;0@?@"), (3, 1, vec![RED, BACK, RED]));
    assert_eq!(sixel(&[7], "#1;2;100;0;0@?@"), (3, 1, vec![RED, BACK, RED]));
    assert_eq!(sixel(&[7, 2], "#1;2;100;0;0@?@"), (3, 1, vec![RED, BACK, RED]));
    // Two colours in the same rows, and then the next ones.
    let (width, height, pixels) = sixel(square, "#1;2;100;0;0#2;2;0;0;100#1@?$#2?@-#1@");
    assert_eq!((width, height), (2, 7));
    assert_eq!((pixels[0], pixels[1], pixels[12], pixels[13], pixels[2]), (RED, 0xff0000ff, RED, 0, 0));
    // The size that it names, which is only for the background if more is drawn.
    assert_eq!(sixel(&[0, 0], "\"1;1;2;3"), (2, 3, vec![BACK; 6]));
    assert_eq!(sixel(square, "\"1;1;2;1#1;2;100;0;0!4@"), (4, 1, vec![RED; 4]));
    // Pixels are twice as high as wide, unless it says otherwise.
    assert_eq!(sixel(&[], "@").1, 2);
    assert_eq!(sixel(&[0, 1], "@").1, 2);
    assert_eq!(sixel(&[2, 1], "@").1, 5);
    assert_eq!(sixel(&[2, 1], "\"1;1@").1, 1);
    assert_eq!((sixel(&[9, 1], "\"1;3@").0, sixel(&[9, 1], "\"3;1@").1), (3, 3));
    // Colours by hue, where blue is 0. Red is 120 and green 240.
    let color = |text: &str| sixel(square, &format!("#5;1;{text}@")).2[0];
    assert_eq!([color("0;50;100"), color("120;50;100"), color("240;50;100")], [0xff0000ff, 0xffff0000, 0xff00ff00]);
    assert_eq!([color("180;50;100"), color("60;50;100"), color("300;50;100")], [0xffffff00, 0xffff00ff, 0xff00ffff]);
    assert_eq!([color("77;0;100"), color("77;100;100"), color("77;50;0")], [0xff000000, 0xffffffff, 0xff808080]);
    assert_eq!(color("360;50;100"), 0xff0000ff);
    assert_eq!(color("120;75;100"), 0xffff8080);
    // The first colours, which are those of a VT340.
    let first: Vec<u32> = (0..16).map(|it| sixel(square, &format!("#{it}@")).2[0]).collect();
    assert_eq!(first[..5], [0xff000000, 0xff3333cc, 0xffcc2121, 0xff33cc33, 0xffcc33cc]);
    assert_eq!(first[15], 0xffcccccc);
    // Nonsense doesn't make it large or slow.
    assert!(sixel::decode(&[], b"", 0).is_none());
    assert!(sixel::decode(&[], b"$$--#1;2;3-", 0).is_none());
    assert_eq!(sixel(square, "\"1;1;99999999;99999999@").0, 1);
    let start = Instant::now();
    sixel::decode(square, "!99999999~$".repeat(300_000).as_bytes(), 0);
    sixel::decode(square, "-".repeat(10_000_000).as_bytes(), 0);
    assert!(start.elapsed().as_secs_f64() < 2.0);
}

// ---- Kitty's graphics ----

const CELL: (usize, usize) = (10, 20);

fn base64(data: &[u8]) -> String {
    const LETTERS: &[u8] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = String::new();
    for part in data.chunks(3) {
        let bits = part.iter().fold(0u32, |bits, byte| bits << 8 | *byte as u32) << (8 * (3 - part.len()));
        (0..=part.len()).for_each(|it| out.push(LETTERS[(bits >> (18 - it * 6) & 63) as usize] as char));
        (part.len()..3).for_each(|_| out.push('='));
    }
    out
}

/// An image where each pixel is another one: red is its column and green its row.
fn sample(width: usize, height: usize) -> Vec<u8> {
    (0..width * height).flat_map(|it| [(it % width) as u8, (it / width) as u8, 7, 255]).collect()
}

/// Its answers and everything else that the terminal has to do.
fn send(store: &mut Store, control: &str, data: &[u8]) -> (Vec<String>, Vec<Action>) {
    let mut replies = Vec::new();
    let mut others = Vec::new();
    for it in store.command(format!("G{control};{}", base64(data)).as_bytes(), CELL) {
        match it {
            Action::Reply(text) => replies.push(String::from(text.strip_prefix("\x1b_G").unwrap().strip_suffix("\x1b\\").unwrap())),
            other => others.push(other),
        }
    }
    (replies, others)
}

fn placed(actions: &[Action]) -> &Placement {
    match actions {
        [Action::Place(it)] => it,
        _ => panic!("{} other actions", actions.len()),
    }
}

fn deleted(actions: &[Action]) -> (Area, bool) {
    match actions {
        [Action::Delete(area, frees)] => (area.clone(), *frees),
        _ => panic!("{} other actions", actions.len()),
    }
}

#[test]
fn receives_images() {
    let mut store = Store::new();
    let data = sample(4, 3);
    // The answers, and who gets one.
    assert_eq!(send(&mut store, "i=31,s=1,v=1,a=q,t=d,f=24", &[1, 2, 3]).0, ["i=31;OK"]);
    assert!(send(&mut store, "a=p,i=31", &[]).0[0].starts_with("i=31;ENOENT:"));
    assert_eq!(send(&mut store, "i=1,s=4,v=3", &data).0, ["i=1;OK"]);
    assert!(send(&mut store, "i=1,s=4,v=3,q=1", &data).0.is_empty());
    assert!(send(&mut store, "s=4,v=3", &data).0.is_empty());
    assert!(send(&mut store, "i=1,s=4,v=4", &data).0[0].starts_with("i=1;ENODATA:"));
    assert!(send(&mut store, "i=1,s=4,v=4,q=1", &data).0[0].starts_with("i=1;ENODATA:"));
    assert!(send(&mut store, "i=1,s=4,v=4,q=2", &data).0.is_empty());
    assert!(send(&mut store, "i=1,I=2,s=4,v=3", &data).0[0].starts_with("i=1,I=2;EINVAL:"));
    assert!(send(&mut store, "i=1", &data).0[0].starts_with("i=1;EINVAL:"));
    assert!(send(&mut store, "i=1,f=8,s=4,v=3", &data).0[0].starts_with("i=1;EINVAL:"));
    assert!(send(&mut store, "i=1,s=4,v=3,o=x", &data).0[0].starts_with("i=1;EINVAL:"));
    assert!(send(&mut store, "i=1,s=99999,v=99999", &data).0[0].starts_with("i=1;EFBIG:"));
    assert!(send(&mut store, "i=1,s=1,v=1", &vec![0; 9000]).0[0].starts_with("i=1;EFBIG:"));
    // A number instead of an id gets the lowest free one.
    assert_eq!(send(&mut store, "I=5,s=4,v=3", &data).0, ["i=2,I=5;OK"]);
    assert_eq!(send(&mut store, "I=5,s=4,v=3", &data).0, ["i=3,I=5;OK"]);
    let (replies, actions) = send(&mut store, "a=p,I=5,p=9", &[]);
    assert_eq!((&replies[0][..], placed(&actions).image, placed(&actions).placement), ("i=3,I=5,p=9;OK", 3, 9));

    // Pixels in three formats, whole and in parts.
    let (_, actions) = send(&mut store, "a=T,s=4,v=3", &data);
    let it = placed(&actions);
    assert_eq!((it.width, it.height, it.columns, it.rows, it.moves_cursor, it.is_virtual), (4, 3, 1, 1, true, false));
    assert_eq!((it.pixels[0], it.pixels[11]), (0xff000007, 0xff030207));
    let whole = it.pixels.clone();
    let rgb: Vec<u8> = data.chunks_exact(4).flat_map(|it| it[..3].to_vec()).collect();
    assert_eq!(placed(&send(&mut store, "a=T,s=4,v=3,f=24", &rgb).1).pixels, whole);
    assert!(send(&mut store, "a=T,i=8,s=4,v=3,m=1", &data[..15]).1.is_empty());
    assert!(send(&mut store, "m=1", &data[15..30]).1.is_empty());
    let (replies, actions) = send(&mut store, "m=0", &data[30..]);
    assert_eq!((replies, &placed(&actions).pixels), (vec![String::from("i=8;OK")], &whole));
    // Deleting anything gives up what was sent so far.
    send(&mut store, "a=T,i=8,s=4,v=3,m=1", &data[..15]);
    send(&mut store, "a=d,d=i,i=99", &[]);
    assert!(send(&mut store, "m=0", &data[15..]).1.is_empty());
    // Clear pixels are premultiplied.
    assert_eq!(placed(&send(&mut store, "a=T,s=1,v=1", &[255, 100, 0, 51]).1).pixels[0], 0x33331400);
    // Packed: as zlib without compression.
    let mut packed = vec![0x78, 1, 1, 48, 0, 207, 255];
    packed.extend(&data);
    packed.extend([0; 4]);
    assert_eq!(placed(&send(&mut store, "a=T,s=4,v=3,o=z", &packed).1).pixels, whole);
    assert!(send(&mut store, "i=1,s=4,v=3,o=z", &packed[..30]).0[0].starts_with("i=1;EINVAL:"));
    // PNG, whose size isn't given.
    let png = std::fs::read(format!("{}/plain.png", folder())).unwrap();
    let it = send(&mut store, "a=T,f=100", &png).1;
    assert_eq!((placed(&it).width, placed(&it).height, placed(&it).columns, placed(&it).rows), (90, 70, 9, 4));
    assert!(send(&mut store, "i=7,f=100", &png[..500]).0[0].starts_with("i=7;EBADPNG:"));

    // What a program can ask for.
    assert_eq!(send(&mut store, "a=q,i=31,e=T,U=1,C=1", &[]).0, ["i=31,e=T,C=1,U=1;OK"]);
    assert_eq!(send(&mut store, "a=q,i=31,e=f,r=1,X=1,f=24", &[]).0, ["i=31,e=f,f=24,r=1,X=1;OK"]);
    assert_eq!(send(&mut store, "a=q,i=31,e=T,f=8,t=s,o=z,U=2", &[]).0, ["i=31,e=T,t=s,o=z;OK"]);
    assert_eq!(send(&mut store, "a=q,i=31,e=y,U=1", &[]).0, ["i=31;OK"]);
}

#[test]
fn reads_files() {
    let mut store = Store::new();
    let own = std::env::temp_dir().join(format!("images-more-{}", std::process::id()));
    std::fs::create_dir_all(&own).unwrap();
    let data = sample(4, 3);
    let write = |name: &str| {
        std::fs::write(own.join(name), &data).unwrap();
        own.join(name)
    };
    let bytes = |path: &PathBuf| path.to_str().unwrap().as_bytes().to_vec();
    const BAD: &str = "i=1;EBADF:Failed to read image file";
    let plain = write("plain");
    assert_eq!(send(&mut store, "i=1,s=4,v=3,t=f", &bytes(&plain)).0, ["i=1;OK"]);
    assert_eq!(send(&mut store, "i=1,s=2,v=1,t=f,O=8,S=8", &bytes(&plain)).0, ["i=1;OK"]);
    assert_eq!(placed(&send(&mut store, "a=p,i=1", &[]).1).pixels[..], [0xff020007, 0xff030007]);
    // Every reason not to read one looks the same.
    assert_eq!(send(&mut store, "i=1,s=4,v=4,t=f", &bytes(&plain)).0, [BAD]);
    assert_eq!(send(&mut store, "i=1,f=100,t=f", &bytes(&plain)).0, [BAD]);
    assert_eq!(send(&mut store, "i=1,s=1,v=1,t=f,S=49", &bytes(&plain)).0, ["i=1;OK"]);
    assert_eq!(send(&mut store, "i=1,f=100,t=f,S=49", &bytes(&plain)).0, [BAD]);
    for path in ["/nowhere", "/dev/zero", "/proc/self/exe", "/tmp", "", "relative", "/tmp/\0"] {
        assert_eq!(send(&mut store, "i=1,s=1,v=1,t=f", path.as_bytes()).0, [BAD], "{path}");
    }
    // Only files that were made for this are deleted.
    assert_eq!(send(&mut store, "i=1,s=4,v=3,t=t", &bytes(&plain)).0, ["i=1;OK"]);
    assert!(plain.exists());
    let named = write("tty-graphics-protocol-1");
    assert_eq!(send(&mut store, "i=1,s=4,v=3,t=f", &bytes(&named)).0, ["i=1;OK"]);
    assert!(named.exists());
    let link = own.join("tty-graphics-protocol-2");
    std::os::unix::fs::symlink(&plain, &link).unwrap();
    assert_eq!(send(&mut store, "i=1,s=4,v=3,t=t", &bytes(&link)).0, ["i=1;OK"]);
    assert!(plain.exists());
    assert_eq!(send(&mut store, "i=1,s=4,v=3,t=t", &bytes(&named)).0, ["i=1;OK"]);
    assert!(!named.exists());
    let _ = std::fs::remove_dir_all(&own);
    // Shared memory.
    let name = format!("images-more-{}", std::process::id());
    let path = PathBuf::from("/dev/shm").join(&name);
    for start in ["/", ""] {
        std::fs::write(&path, &data).unwrap();
        assert_eq!(send(&mut store, "i=1,s=4,v=3,t=s", format!("{start}{name}").as_bytes()).0, ["i=1;OK"]);
        assert!(!path.exists());
    }
    for name in ["../../etc/passwd", "a/b", "/", ".."] {
        assert_eq!(send(&mut store, "i=1,s=1,v=1,t=s", name.as_bytes()).0, [BAD]);
    }
}

#[test]
fn places_images() {
    let mut store = Store::new();
    send(&mut store, "i=1,s=40,v=30", &sample(40, 30));
    let place = |store: &mut Store, control: &str| -> Placement { placed(&send(store, &format!("a=p,i=1,{control}"), &[]).1).clone() };
    let size = |it: &Placement| (it.width, it.height, it.columns, it.rows, it.x, it.y);
    assert_eq!(size(&place(&mut store, "")), (40, 30, 4, 2, 0, 0));
    assert_eq!(size(&place(&mut store, "X=3,Y=12")), (40, 30, 5, 3, 3, 12));
    assert_eq!(size(&place(&mut store, "X=99")), (40, 30, 5, 2, 9, 0));
    // One side follows from the other, and with both the image is in the middle.
    assert_eq!(size(&place(&mut store, "c=8")), (80, 60, 8, 3, 0, 0));
    assert_eq!(size(&place(&mut store, "r=3")), (80, 60, 8, 3, 0, 0));
    assert_eq!(size(&place(&mut store, "c=8,r=5")), (80, 60, 8, 5, 0, 20));
    assert_eq!(size(&place(&mut store, "c=12,r=3")), (80, 60, 12, 3, 20, 0));
    // A part of it. The one below doesn't go further than the image.
    let it = place(&mut store, "x=10,y=5,w=3,h=2");
    assert_eq!((size(&it), it.pixels[0], it.pixels[5]), ((3, 2, 1, 1, 0, 0), 0xff0a0507, 0xff0c0607));
    assert_eq!(size(&place(&mut store, "x=30,y=25")), (10, 5, 1, 1, 0, 0));
    assert!(send(&mut store, "a=p,i=1,x=40", &[]).0[0].starts_with("i=1;EINVAL:"));
    assert!(send(&mut store, "a=p,i=1,c=60000,r=60000", &[]).0[0].starts_with("i=1;EINVAL:"));
    let it = place(&mut store, "x=10,y=6,w=2,h=2,c=1,r=1");
    assert_eq!((it.pixels[0], it.pixels[9], it.pixels[99]), (0xff0a0607, 0xff0b0607, 0xff0b0707));
    // The same pixels are there only once.
    let (first, second) = (place(&mut store, "c=8"), place(&mut store, "c=8,z=-5,C=1"));
    assert!(Rc::ptr_eq(&first.pixels, &second.pixels) && first.key != second.key);
    assert_eq!((first.z, first.moves_cursor, second.z, second.moves_cursor), (0, true, -5, false));
    // One with the same ids replaces the other.
    let (first, second) = (place(&mut store, "p=3"), place(&mut store, "p=3,c=2"));
    assert_eq!((first.key == second.key, second.columns), (true, 2));
    let it = place(&mut store, "U=1,c=4,r=2,p=5");
    assert_eq!((it.is_virtual, it.moves_cursor, it.columns), (true, false, 4));
    // Relative ones.
    let it = place(&mut store, "p=6,P=1,Q=5,H=-2,V=3");
    assert_eq!((it.parent.unwrap().1, it.parent.unwrap().2, it.moves_cursor), (-2, 3, false));
    assert!(send(&mut store, "a=p,i=1,p=7,P=1,Q=99", &[]).0[0].starts_with("i=1,p=7;ENOPARENT:"));
    assert!(send(&mut store, "a=p,i=1,p=7,P=1,Q=5,U=1", &[]).0[0].starts_with("i=1,p=7;EINVAL:"));
    place(&mut store, "p=7,P=1,Q=6");
    assert!(send(&mut store, "a=p,i=1,p=6,P=1,Q=7", &[]).0[0].starts_with("i=1,p=6;ECYCLE:"));
    (8..18).for_each(|it| drop(place(&mut store, &format!("p={it},P=1,Q={}", it - 1))));
    let deep = (18..30).find(|it| !send(&mut store, &format!("a=p,i=1,p={it},P=1,Q={}", it - 1), &[]).0[0].ends_with("OK"));
    assert!(deep.is_some());
}

#[test]
fn deletes_images() {
    let mut store = Store::new();
    let data = sample(4, 3);
    let key = |actions: &[Action]| placed(actions).key;
    let exists = |store: &mut Store, id: u32| {
        let actions = send(store, &format!("a=p,i={id}"), &[]).1;
        actions.iter().for_each(|it| if let Action::Place(it) = it { drop(store.gone(&[it.key], false)) });
        !actions.is_empty()
    };
    let a = key(&send(&mut store, "a=T,i=1,s=4,v=3", &data).1);
    let b = key(&send(&mut store, "a=p,i=1,p=2", &[]).1);
    assert_eq!(deleted(&send(&mut store, "a=d,d=i,i=1,p=2", &[]).1), (Area::Keys(vec![b]), false));
    assert_eq!(deleted(&send(&mut store, "a=d,d=i,i=1", &[]).1), (Area::Keys(vec![a]), false));
    assert!(exists(&mut store, 1));
    send(&mut store, "a=d,d=I,i=1", &[]);
    assert!(!exists(&mut store, 1));
    // The terminal knows what is where, and says what has gone.
    let a = key(&send(&mut store, "a=T,i=1,s=4,v=3", &data).1);
    let b = key(&send(&mut store, "a=p,i=1", &[]).1);
    assert_eq!(deleted(&send(&mut store, "a=d", &[]).1), (Area::Visible, false));
    assert_eq!(deleted(&send(&mut store, "a=d,d=P,x=3,y=4", &[]).1), (Area::Cell(2, 3, None), true));
    assert_eq!(deleted(&send(&mut store, "a=d,d=q,x=3,y=4,z=-1", &[]).1), (Area::Cell(2, 3, Some(-1)), false));
    assert_eq!(deleted(&send(&mut store, "a=d,d=x,x=1", &[]).1), (Area::Column(0), false));
    assert_eq!(deleted(&send(&mut store, "a=d,d=Y,y=1", &[]).1), (Area::Row(0), true));
    assert_eq!(deleted(&send(&mut store, "a=d,d=c", &[]).1), (Area::Cursor, false));
    assert!(store.gone(&[a], true).is_empty() && exists(&mut store, 1));
    store.gone(&[b], true);
    assert!(!exists(&mut store, 1));
    // By height, by range and by number.
    let a = key(&send(&mut store, "a=T,i=1,s=4,v=3,z=-7", &data).1);
    send(&mut store, "a=T,i=2,s=4,v=3,z=-7,U=1", &data);
    assert_eq!(deleted(&send(&mut store, "a=d,d=Z,z=-7", &[]).1), (Area::Keys(vec![a]), true));
    assert!(!exists(&mut store, 1) && exists(&mut store, 2));
    (3..7).for_each(|it| drop(send(&mut store, &format!("i={it},s=4,v=3"), &data)));
    send(&mut store, "a=d,d=R,x=3,y=5", &[]);
    assert_eq!([2, 3, 4, 5, 6].map(|it| exists(&mut store, it)), [true, false, false, false, true]);
    send(&mut store, "I=9,s=4,v=3", &data);
    send(&mut store, "I=9,s=4,v=3", &data);
    send(&mut store, "a=d,d=N,I=9", &[]);
    assert_eq!(send(&mut store, "a=p,I=9", &[]).0, ["i=1,I=9;OK"]);
    // A new image with the same id takes the old one's placements away, and a parent its children.
    let a = key(&send(&mut store, "a=T,i=20,p=1,s=4,v=3", &data).1);
    let b = key(&send(&mut store, "a=T,i=21,p=1,s=4,v=3,P=20,Q=1", &data).1);
    let actions = send(&mut store, "i=20,s=4,v=3", &data).1;
    assert_eq!(deleted(&actions), (Area::Keys(vec![a, b]), false));
    let a = key(&send(&mut store, "a=p,i=20,p=1", &[]).1);
    let b = key(&send(&mut store, "a=p,i=21,p=1,P=20", &[]).1);
    assert_eq!(store.gone(&[a], false), [b]);
}

#[test]
fn keeps_only_so_much() {
    let mut store = Store::new();
    // Each has 16 MB, so that there is room for less than 20 of them.
    let data = vec![1u8; 2000 * 2000 * 4];
    let first = placed(&send(&mut store, "a=T,i=1,s=2000,v=2000", &data).1).key;
    let mut lost = Vec::new();
    for id in 2..=25 {
        let (replies, actions) = send(&mut store, &format!("i={id},s=2000,v=2000"), &data);
        assert_eq!(replies, [format!("i={id};OK")]);
        lost.extend(actions);
    }
    // The first one is shown, so others go before it.
    assert!(lost.is_empty());
    let there: Vec<u32> = (1..=25).filter(|id| send(&mut store, &format!("a=p,i={id},C=1"), &[]).0[0].ends_with("OK")).collect();
    assert_eq!((there[0], there.len(), there[1], there[19]), (1, 20, 7, 25));
    // Now all of them are, so the oldest one goes.
    let actions = send(&mut store, "i=30,s=2000,v=2000", &data).1;
    assert!(matches!(deleted(&actions), (Area::Keys(keys), false) if keys[0] == first));
    // Large copies count too, for as long as someone has them.
    let mut store = Store::new();
    send(&mut store, "i=1,s=1,v=1", &data[..4]);
    let mut kept = Vec::new();
    let failed = (1..20).find(|it| {
        let (replies, actions) = send(&mut store, &format!("a=p,i=1,c={},r=250", 500 + it), &[]);
        kept.extend(actions);
        !replies[0].ends_with("OK")
    });
    assert_eq!(failed, None);
    let failed = (1..20).find(|it| {
        let (replies, actions) = send(&mut store, &format!("a=p,i=1,c={},r=280", 560 + it), &[]);
        kept.extend(actions);
        !replies[0].ends_with("OK")
    });
    assert_eq!(failed, None);
    send(&mut store, "i=2,s=2000,v=1000", &data[..8_000_000]);
    let failed = (1..40).find(|it| {
        let (replies, actions) = send(&mut store, &format!("a=p,i=2,x={it},c=700"), &[]);
        kept.extend(actions);
        !replies[0].ends_with("OK")
    });
    assert!(failed.is_some());
    kept.clear();
    assert_eq!(send(&mut store, "a=p,i=2,x=50,c=700", &[]).0, ["i=2;OK"]);
}

#[test]
fn moves_images() {
    let mut store = Store::new();
    let fill = |color: [u8; 4]| color.repeat(16);
    let (red, green, blue) = (0xffff0000u32, 0xff00ff00u32, 0xff0000ffu32);
    let key = placed(&send(&mut store, "a=T,i=1,s=4,v=4", &fill([255, 0, 0, 255])).1).key;
    let shows = |actions: &[Action]| -> Option<u32> {
        match actions {
            [] => None,
            [Action::Show(it, pixels)] if *it == key => Some(pixels[5]),
            _ => panic!(),
        }
    };
    assert_eq!(send(&mut store, "a=f,i=1,s=4,v=4,z=100", &fill([0, 255, 0, 255])).0, ["i=1;OK"]);
    // A small square on a copy of the second frame.
    assert_eq!(send(&mut store, "a=f,i=1,s=2,v=2,x=1,y=1,c=2,z=50", &fill([0, 0, 255, 255])[..16]).0, ["i=1;OK"]);
    assert!(send(&mut store, "a=f,i=1,s=2,v=2,x=3,y=1", &fill([0; 4])[..16]).0[0].starts_with("i=1;EINVAL:"));
    assert!(send(&mut store, "a=f,i=2,s=2,v=2", &fill([0; 4])[..16]).0[0].starts_with("i=2;ENOENT:"));
    assert!(send(&mut store, "a=f,i=1,s=2,v=2,c=9", &fill([0; 4])[..16]).0[0].starts_with("i=1;ENOENT:"));
    // The program chooses the frame.
    let (replies, actions) = send(&mut store, "a=a,i=1,c=3", &[]);
    assert_eq!((replies.len(), shows(&actions)), (0, Some(blue)));
    let Action::Show(_, pixels) = &actions[0] else { panic!() };
    assert_eq!((pixels[0], pixels[10], pixels[15]), (green, blue, green));
    assert_eq!(shows(&send(&mut store, "a=a,i=1,c=1", &[]).1), Some(red));
    assert!(send(&mut store, "a=a,i=5,c=1", &[]).0[0].starts_with("i=5;ENOENT:"));
    // The terminal does. The first frame has no time of its own, so it is only shown until it starts.
    assert_eq!(store.tick(1000).1, None);
    assert!(send(&mut store, "a=a,i=1,s=3,v=1", &[]).1.is_empty());
    let step = |store: &mut Store, now: u64| {
        let (actions, next) = store.tick(now);
        (shows(&actions), next)
    };
    assert_eq!(step(&mut store, 1000), (Some(green), Some(1100)));
    assert_eq!(step(&mut store, 1099), (None, Some(1100)));
    assert_eq!(step(&mut store, 1100), (Some(blue), Some(1150)));
    assert_eq!(step(&mut store, 1150), (Some(green), Some(1250)));
    send(&mut store, "a=a,i=1,r=1,z=30", &[]);
    assert_eq!(step(&mut store, 1300), (Some(red), Some(1330)));
    // After a long time it doesn't hurry.
    let (_, next) = step(&mut store, 9_000_000);
    assert!((9_000_000..9_000_101).contains(&next.unwrap()));
    send(&mut store, "a=a,i=1,s=1,c=1", &[]);
    assert_eq!(step(&mut store, 9_000_500), (None, None));
    // Twice, and then it stays at the last frame.
    send(&mut store, "a=a,i=1,s=3,v=3", &[]);
    let mut seen = Vec::new();
    let mut now = 10_000_000;
    while let (color, Some(next)) = step(&mut store, now) {
        seen.extend(color);
        now = next;
    }
    assert_eq!(seen, [green, blue, red, green, blue]);
    // While it is loading, it waits for more frames at the end.
    send(&mut store, "a=a,i=1,s=1,c=2", &[]);
    send(&mut store, "a=a,i=1,s=2", &[]);
    assert_eq!(step(&mut store, 0), (None, Some(100)));
    assert_eq!(step(&mut store, 100), (Some(blue), Some(150)));
    assert_eq!(step(&mut store, 150), (None, None));
    send(&mut store, "a=f,i=1,s=4,v=4", &fill([1, 2, 3, 255]));
    assert_eq!(step(&mut store, 200), (Some(0xff010203), Some(240)));

    // Changes to frames that are there: here half of the shown one's.
    send(&mut store, "a=a,i=1,s=1,c=1", &[]);
    let (_, actions) = send(&mut store, "a=f,i=1,r=1,s=4,v=4", &fill([0, 0, 255, 51]));
    assert_eq!(shows(&actions), Some(0xffcc0033));
    assert_eq!(shows(&send(&mut store, "a=f,i=1,r=1,s=4,v=4,X=1", &fill([0, 0, 255, 51])).1), Some(0x33000033));
    let (replies, actions) = send(&mut store, "a=c,i=1,r=2,c=1,w=2,h=2,x=1,y=1", &[]);
    assert_eq!((&replies[0][..], shows(&actions)), ("i=1;OK", Some(green)));
    assert!(send(&mut store, "a=c,i=1,r=2,c=9", &[]).0[0].starts_with("i=1;ENOENT:"));
    assert!(send(&mut store, "a=c,i=1,r=2,c=1,w=4,x=1", &[]).0[0].starts_with("i=1;EINVAL:"));
    assert!(send(&mut store, "a=c,i=1,r=1,c=1,w=2,h=2,x=1,y=1", &[]).0[0].starts_with("i=1;EINVAL:"));
    assert_eq!(send(&mut store, "a=c,i=1,r=1,c=1,w=2,h=2,x=2,y=2", &[]).0, ["i=1;OK"]);
    // A new frame on a colour, and then all but the first are deleted.
    send(&mut store, "a=f,i=1,s=1,v=1,Y=4278190335", &[0, 0, 0, 255]);
    assert_eq!(shows(&send(&mut store, "a=a,i=1,c=5", &[]).1), Some(red));
    assert_eq!(shows(&send(&mut store, "a=d,d=f,i=1", &[]).1), Some(green));
    assert!(send(&mut store, "a=a,i=1,c=2", &[]).1.is_empty());
}

#[test]
fn reads_placeholders() {
    // The example from the description, for the image 42, and one with a third accent.
    assert_eq!(kitty::mark_number('\u{305}'), Some(0));
    assert_eq!([kitty::mark_number('\u{30d}'), kitty::mark_number('\u{30e}'), kitty::mark_number('\u{300}')], [Some(1), Some(2), None]);
    assert_eq!((kitty::mark_number('\u{1d244}'), kitty::mark_number('a')), (Some(296), None));
    let piece = |marks: &[char], left: Option<Piece>| kitty::piece(42, 0, marks, left);
    let it = |image: u32, row: u32, column: u32| Piece { image, placement: 0, row, column };
    assert_eq!(piece(&['\u{30d}', '\u{305}'], None), it(42, 1, 0));
    assert_eq!(piece(&['\u{30d}', '\u{305}', '\u{30e}'], None), it(33554474, 1, 0));
    // What is missing follows from the cell on the left.
    let left = Some(it(33554474, 1, 4));
    assert_eq!(piece(&[], left), it(33554474, 1, 5));
    assert_eq!(piece(&['\u{30d}'], left), it(33554474, 1, 5));
    assert_eq!(piece(&['\u{305}'], left), it(42, 0, 0));
    assert_eq!(piece(&['\u{30d}', '\u{305}'], left), it(42, 1, 0));
    assert_eq!(kitty::piece(43, 0, &[], left), it(43, 0, 0));
    assert_eq!(kitty::piece(42, 1, &[], left), Piece { image: 42, placement: 1, row: 0, column: 0 });
}

#[test]
fn survives_any_command() {
    let mut random = Random(77);
    let times: usize = std::env::var("TIMES").ok().and_then(|it| it.parse().ok()).unwrap_or(60);
    for _ in 0..8 {
        let mut store = Store::new();
        let mut now = 0;
        let mut there: Vec<(u64, Rc<Vec<u32>>)> = Vec::new();
        for _ in 0..times * 100 {
            let mut control = format!("a={}", ["t", "T", "p", "d", "f", "a", "c", "q", "T", "p"][random.next(10)]);
            for _ in 0..random.next(9) {
                let letter = b"iIpstvxywhXYcrzCUPQHVdfmqoSOeUcri"[random.next(33)] as char;
                let value = match letter {
                    'd' => String::from(["a", "I", "z", "f", "F", "r", "R", "N", "p"][random.next(9)]),
                    't' | 'o' | 'e' => String::from(["d", "z", "T", "f"][random.next(4)]),
                    'f' => String::from(["24", "32", "100", "8"][random.next(4)]),
                    's' | 'v' => format!("{}", random.next(6)),
                    // Mostly small ones, since those are more likely to mean something.
                    _ => format!("{}", [random.next(5), random.next(5), random.next(40), random.next(1 << 40)][random.next(4)] as i64 - 1),
                };
                control += &format!(",{letter}={value}");
            }
            let data: Vec<u8> = (0..random.next(160)).map(|_| random.next(256) as u8).collect();
            let mut actions = store.command(format!("{control};{}", base64(&data)).as_bytes(), (random.next(12), random.next(24)));
            now += random.next(100) as u64;
            actions.extend(store.tick(now).0);
            for it in actions {
                match it {
                    Action::Place(it) => {
                        assert_eq!(it.pixels.len(), it.width * it.height);
                        assert!(it.columns > 0 && it.rows > 0);
                        there.retain(|(key, _)| *key != it.key);
                        there.push((it.key, it.pixels));
                    }
                    Action::Show(key, pixels) => {
                        let old = there.iter_mut().find(|it| it.0 == key).expect("shows only what is there");
                        assert_eq!(old.1.len(), pixels.len());
                        old.1 = pixels;
                    }
                    Action::Delete(Area::Keys(keys), _) => there.retain(|(key, _)| !keys.contains(key)),
                    Action::Delete(_, frees) => {
                        let keys: Vec<u64> = there.iter().map(|it| it.0).filter(|key| key % 3 == 0).collect();
                        let more = store.gone(&keys, frees);
                        there.retain(|(key, _)| !keys.contains(key) && !more.contains(key));
                    }
                    Action::Reply(text) => assert!(text[3..text.len() - 2].bytes().all(|byte| (32..127).contains(&byte))),
                }
            }
        }
        store.clear();
    }
}
