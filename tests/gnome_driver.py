"""The keyboard, the pointer and pictures in the hidden GNOME Shell that tests/gnome.sh starts."""
import os, subprocess, sys, time
import gi
from gi.repository import Gio, GLib

bus = Gio.bus_get_sync(Gio.BusType.SESSION)
OUT, TEMP = os.environ["OUT"], os.environ["OT_TEMP"]
failed = 0

def call(name, path, face, method, args=None, wait=10000):
    return bus.call_sync(name, path, face, method, args, None, Gio.DBusCallFlags.NONE, wait, None)

def until(test, wait=8):
    end = time.time() + wait
    while time.time() < end:
        try:
            found = test()
            if found: return found
        except (GLib.Error, OSError, ValueError): pass
        time.sleep(0.05)
    return None

def check(name, got, wanted):
    global failed
    if got == wanted: print("ok   " + name, flush=True)
    else:
        failed = 1
        print(f"FAIL {name}: wanted {wanted!r}, got {got!r}", flush=True)

# The shell takes pictures only for the names of GNOME's own parts, and this bus is ours.
Gio.bus_own_name_on_connection(bus, "org.gnome.SettingsDaemon.MediaKeys", Gio.BusNameOwnerFlags.NONE, None, None)
REMOTE = "org.gnome.Mutter.RemoteDesktop"
session = until(lambda: call(REMOTE, "/org/gnome/Mutter/RemoteDesktop", REMOTE, "CreateSession").unpack()[0], 20)
if not session: sys.exit("the shell has no remote desktop")
call(REMOTE, session, REMOTE + ".Session", "Start")

def send(method, args):
    call(REMOTE, session, REMOTE + ".Session", method, args)
    time.sleep(0.012)

CODES = {"ctrl": 29, "shift": 42, "alt": 56, "super": 125, "enter": 28, "esc": 1, "tab": 15, "space": 57, "f11": 87, "left": 105,
    "right": 106, "up": 103, "down": 108, "pgup": 104, "pgdn": 109, "pgdown": 109, "backspace": 14, "home": 102, "end": 107, "minus": 12, "equal": 13, "comma": 51, "dot": 52, "slash": 53, "f10": 68}
CODES.update({f"f{it}": 58 + it for it in range(1, 11)})
CODES.update({letter: code for row, start in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44), ("1234567890", 2)) for code, letter in enumerate(row, start)})

def key(keys, settle=0.25):
    codes = [CODES[it] for it in keys.split("+")]
    for code in codes: send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (code, True)))
    for code in reversed(codes): send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (code, False)))
    time.sleep(settle)

def press(name): send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (CODES[name], True))); time.sleep(.05)
def release(name): send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (CODES[name], False))); time.sleep(.05)

def write(text, settle=0.3):
    """Types on the keyboard, as a person does."""
    shifted = dict(zip('!@#$%^&*()_+{}|:"<>?~', "1234567890-=[]\\;',./`"))
    plain = {"-": 12, "=": 13, "[": 26, "]": 27, "\\": 43, ";": 39, "'": 40, "`": 41, ",": 51, ".": 52, "/": 53, " ": 57, "\n": 28}
    for letter in text:
        upper = letter in shifted or letter.isupper()
        letter = shifted.get(letter, letter.lower())
        code = plain.get(letter) or CODES[letter]
        if upper: send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (42, True)))
        send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (code, True)))
        send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (code, False)))
        if upper: send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (42, False)))
    time.sleep(settle)

def move(x, y):
    send("NotifyPointerMotionRelative", GLib.Variant("(dd)", (-9000.0, -9000.0)))
    send("NotifyPointerMotionRelative", GLib.Variant("(dd)", (float(x), float(y))))
    time.sleep(0.1)

def button(is_down, which=272):
    send("NotifyPointerButton", GLib.Variant("(ib)", (which, is_down)))

def click(x, y, times=1, which=272, settle=0.3):
    move(x, y)
    for _ in range(times): button(True, which), button(False, which)
    time.sleep(settle)

def drag(x, y, to_x, to_y, steps=8):
    move(x, y); button(True)
    for _ in range(steps): send("NotifyPointerMotionRelative", GLib.Variant("(dd)", ((to_x - x) / steps, (to_y - y) / steps)))
    button(False); time.sleep(0.3)

def wheel(steps):
    for _ in range(abs(steps)): send("NotifyPointerAxisDiscrete", GLib.Variant("(ui)", (0, 1 if steps > 0 else -1)))
    time.sleep(0.4)

def shot(name):
    done, file = call("org.gnome.Shell.Screenshot", "/org/gnome/Shell/Screenshot", "org.gnome.Shell.Screenshot", "Screenshot",
        GLib.Variant("(bbs)", (True, False, f"{OUT}/{name}.png"))).unpack()
    print("shot " + file, flush=True)

def lines(path):
    with open(path) as file: return file.read().strip()

class App:
    """openTerm2, with a record of what it says to the compositor."""
    count = 0
    def __init__(self, *args, settle=0.6, command="openterm2", **more):
        App.count += 1
        self.file = f"{TEMP}/app{App.count}.log"
        began = time.time()
        self.process = subprocess.Popen([command, *args], stderr=open(self.file, "w"), env={**os.environ, "WAYLAND_DEBUG": "client", **more})
        if not until(lambda: ".enter(" in "".join(it for it in self.log().splitlines() if "wl_keyboard" in it), 25):
            print("FAIL no window has the keyboard\n" + self.log()[-1500:], flush=True); os._exit(1)
        self.took = time.time() - began
        time.sleep(settle)
    def log(self):
        with open(self.file, errors="replace") as file: return file.read()
    def at(self, x, y):
        """A place in the window, which GNOME puts in the middle. Less than nothing is from the right or the bottom."""
        surface = self.said(".get_toplevel(")[-1].split(".get_toplevel(")[0].split()[-1]
        width, height = [int(it) for it in self.said(surface + ".set_window_geometry(")[-1].split("(")[-1].rstrip(")").split(",")[2:]]
        left, top = 66 + (1534 - width) // 2, 32 + (968 - height) // 2
        return left + x + (width if x < 0 else 0), top + y + (height if y < 0 else 0)
    def said(self, words): return [it for it in self.log().splitlines() if words in it]
    def runs(self): return self.process.poll() is None
    def shells(self): return len(subprocess.run(["pgrep", "-P", str(self.process.pid), "-x", "bash"], capture_output=True, text=True).stdout.split())
    def stop(self): self.process.terminate(); self.process.wait()
