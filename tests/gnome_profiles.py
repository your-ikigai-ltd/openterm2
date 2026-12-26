"""Profiles and window arrangements in the settings window. tests/gnome.sh tests/gnome_profiles.py runs this."""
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
began = time.time(); key("ctrl+comma", .1)
until(lambda: len(app.said(".get_toplevel(")) == 2, 15); print(f"the settings took {time.time() - began:.1f} s"); time.sleep(1.2); shot("settings-opened")
find("name:"); key("ctrl+a", .1); write("Mine\n", .5)
check("a profile's name", saved("name = Mine"), True)
click(*PLUS, settle=.8)
check("another profile", saved("[New Profile]"), True)
find("name:"); key("ctrl+a", .1); write("Server\n", .6)
check("has a name of its own", saved("[Server]") and not saved("[New Profile]", .1), True)
find("runs"); key("space", .4); key("end", .1); key("up", .1); key("enter", .8)  # The last one is a web page.
find("command:"); write("echo from-server > ~/server; cat\n", .5); shot("settings-profile")
check("and a command", saved("command = echo from-server > ~/server; cat"), True)
find("save the open"); write("Work\n", .6); shot("settings-arrangements")
check("saves the windows", os.path.exists(os.path.dirname(conf) + "/arrangements/Work"), True)

problems = [it for it in app.log().splitlines() if ("CRITICAL" in it or "WARNING" in it) and "frame_timings" not in it and "file monitor" not in it and "a11y" not in it]
check("no complaints from GTK", problems, [])
check("still running", app.runs(), True)
app.stop()
sys.exit(gnome_driver.failed)
