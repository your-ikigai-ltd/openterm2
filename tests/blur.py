"""What is behind a window: nothing, the desktop, or the desktop blurred. tests/gnome.sh runs this, for each OPENTERM2_UI."""
from gnome_driver import *
import gnome_driver
from PIL import Image, ImageChops, ImageDraw
ui = os.environ.get("OPENTERM2_UI", "gtk4")
# Stripes, so that a picture says how sharp the desktop is behind the window.
wall = Image.new("RGB", (1600, 1000), "#ffffff"); pen = ImageDraw.Draw(wall)
for at in range(0, 1600, 40): pen.rectangle([at, 0, at + 19, 1000], fill="#000000")
wall.save(TEMP + "/wall.png")
for name in ("picture-uri", "picture-uri-dark"): subprocess.run(["gsettings", "set", "org.gnome.desktop.background", name, f"file://{TEMP}/wall.png"])
config = os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"
os.makedirs(os.path.dirname(config), exist_ok=True)
BASE = "background = #204060\nforeground = #ffffff\n"
def settings(text):
    with open(config, "w") as out: out.write(BASE + text)
    time.sleep(1.7)  # It looks at the file once a second, and then the desktop has to draw.
def stripes(name, y=560):
    """The least and the most light in a line through the empty middle of the window."""
    shot(f"blur-{ui}-{name}")
    line = Image.open(f"{OUT}/blur-{ui}-{name}.png").convert("L").crop((640, y, 1040, y + 1))
    low, high = line.getextrema(); print(name, low, high, flush=True)
    return high - low
def changed(one, other):
    """The part of the screen, below GNOME's bar, in which two pictures differ."""
    both = [Image.open(f"{OUT}/blur-{ui}-{it}.png").convert("L").crop((0, 40, 1600, 1000)) for it in (one, other)]
    return ImageChops.difference(*both).point(lambda it: 255 if it > 4 else 0).getbbox()
def near(one, other): return all(abs(a - b) <= 3 for a, b in zip(one, other))

time.sleep(2.5); settings(""); click(1066, 60); key("esc", .5)
app = App("--folder=/usr/share"); write("clear\n")
check("opaque: nothing shows", stripes("opaque"), 0)
settings("opacity = 0.6\n"); clear = stripes("clear")
check("transparent: the stripes show", clear > 60, True)
settings("opacity = 0.6\nblur = yes\n"); soft = stripes("blurred")
check("blurred: they are soft", soft < clear / 3, True)
places = changed("opaque", "clear"), changed("opaque", "blurred"); print(*places)
check("and only behind the terminal", near(*places), True)
low, high = Image.open(f"{OUT}/blur-{ui}-blurred.png").convert("L").crop((640, 560, 1040, 561)).getextrema()
check("and the desktop's light is still there", low > 62 + 10, True)
key("super+up", 1.2); check("maximized: blurred too", stripes("maximized", 800) < clear / 3, True); key("super+down", 1.2)
settings("title_bar = minimal\n"); key("ctrl+shift+t" if ui != "cascabel" else "super+t", 1); write("clear\n"); stripes("minimal-opaque")
settings("opacity = 0.6\nblur = yes\ntitle_bar = minimal\n"); check("minimal: blurred too", stripes("minimal") < clear / 3, True)
# The window starts where a white stripe ends.
before = Image.open(f"{OUT}/blur-{ui}-minimal-opaque.png").convert("L")
top = next(y for y in range(60, 900) if before.getpixel((910, y)) < 100) - 40; own = changed("minimal-opaque", "minimal"); print(own, top)
check("and its bar is as clear as the terminal", own[1] <= top + 4, True)
key("ctrl+shift+n", 1.5); write("clear\n"); check("a new window too", stripes("second") < clear / 3, True)
settings("opacity = 0.6\n"); check("off again: the stripes are back", stripes("off") > 30, True)  # Through two windows, 41 of 255 are left.
settings(""); check("opaque again", stripes("again"), 0)
check("still running", app.runs(), True)
problems = [it for it in app.log().splitlines() if ("CRITICAL" in it or "WARNING" in it or "wl_display" in it and ".error(" in it) and "frame_timings" not in it and "file monitor" not in it]
check("no complaints", problems, [])
app.stop(); sys.exit(gnome_driver.failed)
