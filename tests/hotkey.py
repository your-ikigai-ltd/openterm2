"""Hotkey windows in GNOME: the command for a shortcut of the desktop, losing the keyboard, and the portal's own keys.
tests/gnome.sh tests/hotkey.py runs this."""
from gnome_driver import *
import gnome_driver, glob, json, subprocess
conf = os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"
UI = os.environ.get("OPENTERM2_UI", "gtk4")
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def call(name, **params):
    sock = glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock")[0]
    it = subprocess.run(["python3", f"{root}/utilities/it2", "call", name, json.dumps(params)], env={**os.environ, "OPENTERM2_SOCKET": sock}, capture_output=True, text=True, timeout=15)
    return json.loads(it.stdout or "{}") if it.returncode == 0 else it.stderr
def toggle(name=""): subprocess.run([f"{root}/bin/openterm2", f"--toggle={name}" if name else "--toggle"], timeout=15)
def windows(): return len(call("app.list")["windows"])
def pixel(x, y):
    from PIL import Image
    shot("hotkey-pixel")
    return "#%02x%02x%02x" % Image.open(f"{OUT}/hotkey-pixel.png").convert("RGB").getpixel((x, y))

os.makedirs(os.path.dirname(conf), exist_ok=True)
with open(conf, "a") as out:
    out.write("hotkey = Ctrl+Alt+K\n\n[Drop]\nhotkey_window = yes\nwindow_hotkey = Ctrl+Alt+J\nbackground = #204060\ncolumns = 80\nrows = 20\n")
time.sleep(2.0); click(1066, 60); key("esc", .4)
app = App("--folder=/usr/share")
until(lambda: glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock"), 5); time.sleep(.6)
check("one window at first", windows(), 1)
middle = (800, 560)
is_there = lambda: pixel(*middle) == "#204060"
def comes(what, on=True): check(what, bool(until(lambda: is_there() == on, 3)), True)

# GNOME asks whether the keys are fine, in a dialog of its own.
time.sleep(1.5); shot("hotkey-portal"); click(1034, 406, settle=1.0); shot("hotkey-added")
key("ctrl+alt+j", .8); shot("hotkey-open")
check("the key opens the hotkey window", windows(), 2)
comes("it is on the screen")
write("echo dropped > ~/dropped\n"); check("which has the keyboard", until(lambda: lines(os.environ["HOME"] + "/dropped"), 4), "dropped")
key("ctrl+alt+j", .6); comes("the key puts it away", False)
check("but doesn't close it", windows(), 2)
write("echo behind > ~/behind\n"); check("the window behind has the keyboard", until(lambda: lines(os.environ["HOME"] + "/behind"), 4), "behind")
key("ctrl+alt+j", .6); comes("and brings it back")
check("the same one", windows(), 2)
click(640, 210, settle=.8); shot("hotkey-lost"); comes("a click on another window sends it away", False)
terminal = pixel(700, 700)
key("ctrl+alt+k", .8); shot("hotkey-hidden")
check("the other key hides everything", bool(until(lambda: pixel(700, 700) != terminal, 3)), True)
key("ctrl+alt+k", .8); shot("hotkey-shown")
check("and shows it again", bool(until(lambda: pixel(700, 700) == terminal, 3)), True)
write("echo back > ~/back\n"); check("and brings it back", until(lambda: lines(os.environ["HOME"] + "/back"), 4), "back")

# For desktops without the portal, a shortcut runs a command.
toggle("Drop"); comes("the command does the same")
toggle("Drop"); comes("both ways", False)
check("still the same windows", windows(), 2)
check("still running", app.runs(), True)
print("\n".join(it for it in app.log().splitlines() if "CRITICAL" in it or "panicked" in it)[:1500])
app.stop()
sys.exit(gnome_driver.failed)
