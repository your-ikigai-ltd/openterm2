"""The settings window in GNOME, used with the keyboard and the pointer. tests/gnome.sh tests/gnome_settings.py runs this."""
from gnome_driver import *
import gnome_driver
home, conf = os.environ["HOME"], os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"
# Where the search field and the button for a new profile are, since every toolkit has a title bar of its own.
UI = os.environ.get("UI", "gtk4")
SEARCH, PLUS, STEPS = {"gtk4": ((1228, 229), (361, 847), 3), "gtk3": ((1218, 204), (363, 867), 3), "qt6": ((1218, 200), (364, 873), 4)}[UI]
def file(name): return until(lambda: lines(f"{home}/{name}"), 4)
def find(text):
    """Goes to a setting by the search field, and leaves the keyboard there."""
    click(*SEARCH, 3, settle=.15); write(text, .5); key("enter", .8)
def saved(line, wait=3): return bool(until(lambda: line in lines(conf).splitlines(), wait))
def color(name, x, y):
    from PIL import Image
    shot(name)
    return "#%02x%02x%02x" % Image.open(f"{OUT}/{name}.png").convert("RGB").getpixel((x, y))

time.sleep(2.0); click(1066, 60); key("esc", .4)
app = App("--folder=/usr/share", OPENTERM2_UI=UI)
inside = app.at(60, 420)
key("ctrl+comma", .1); until(lambda: len(app.said(".get_toplevel(")) == 2, 15); time.sleep(1.2)
check("Ctrl and a comma open it", len(app.said(".get_toplevel(")), 2)
shot("settings-general")
find("blinking cursor"); key("space", .4)
check("a check box writes the file", saved("cursor_blink = yes"), True)
key("space", .4); check("and takes it back", saved("cursor_blink = no"), True)
find("type at the start"); write("echo hello > ~/started\n", .4)
check("a text field", saved("send_text = echo hello > ~/started"), True)
find("vertical spacing"); key("right"); key("right", .4)
# On a busy computer a key can stay down long enough to repeat.
height = until(lambda: [int(it.split()[-1]) for it in lines(conf).splitlines() if it.startswith("line_height")], 3)
check("a slider", "a few steps" if height and 100 < height[0] < 140 else height or lines(conf), "a few steps")
find("scrollback lines"); key("ctrl+a", .1); write("5000\n", .4)
check("a number", saved("scrollback = 5000"), True)
find("theme:"); key("space", .5); key("down"); key("enter", .8)
check("a choice", saved("appearance = light"), True)
find("theme:"); key("space", .5); key("up"); key("enter", .8)
check("the first choice is no line in the file", saved("appearance = light", .1), False)

find("color presets"); key("space", .6)
for _ in range(STEPS): key("down", .08)
key("enter", .9); shot("settings-colors")
check("a preset", saved("colors = Dracula"), True)

find("new tab"); key("space", .3); key("ctrl+shift+y", .5)
check("a shortcut", saved("key.new_tab = Ctrl+Shift+Y"), True)
find("copy"); key("space", .3); key("backspace", .5); shot("settings-keys")
check("no shortcut", saved("key.copy = none"), True)

key("esc", .9); check("Escape closes it", (app.runs(), len(app.said("xdg_toplevel") and app.said(".destroy()")) > 0), (True, True))
check("the terminal has the new colours", color("settings-after", *inside), "#282a36")
write("echo typed > ~/typed\n"); check("and the keyboard", file("typed"), "typed")
key("ctrl+shift+y", 1); check("the new shortcut works", until(lambda: app.shells() == 2, 3), True)
check("a new shell gets its text", file("started"), "hello")
key("ctrl+shift+t", .6); check("the old shortcut doesn't", app.shells(), 2)

# Another window, with a process of its own, and somebody who writes the file.
other = App("--folder=/usr/lib", OPENTERM2_UI=UI)
with open(conf) as old: text = old.read()
with open(conf, "w") as new: new.write(text.replace("colors = Dracula", "colors = Nord"))
until(lambda: color("settings-other", *inside) == "#2e3440", 5)
check("the file changes open windows", color("settings-other", *inside), "#2e3440")
other.stop()
problems = [it for it in app.log().splitlines() if ("CRITICAL" in it or "WARNING" in it) and "frame_timings" not in it and "file monitor" not in it and "a11y" not in it]
check("no complaints from GTK", problems, [])
check("still running", app.runs(), True)
app.stop()
sys.exit(gnome_driver.failed)
