"""Starts openTerm2 the way people do: from GNOME's search. tests/gnome.sh runs this. The shell itself doesn't look for
programs where openTerm2 is, as in a real session whose programs are in ~/.local/bin."""
from gnome_driver import *
import gnome_driver
home, usr = os.environ["HOME"], os.environ["OT_USR"]

def running():
    """The programs of openTerm2 that this hidden session has."""
    found = []
    for it in os.listdir("/proc"):
        if not it.isdigit(): continue
        try:
            program = os.readlink(f"/proc/{it}/exe")
            with open(f"/proc/{it}/environ", "rb") as file: mine = f"OT_TEMP={TEMP}".encode() in file.read().split(b"\0")
        except OSError: continue
        if mine and "/openterm2-" in program and "keeper" not in program: found.append((int(it), program))
    return found

os.environ["PATH"] = ":".join(it for it in os.environ["PATH"].split(":") if it != usr + "/bin")
entry = next((it for it in Gio.AppInfo.get_all() if it.get_id() == "openterm2.desktop"), None)
check("the entry is among the apps", bool(entry and entry.should_show()), True)
check("nothing runs before", running(), [])

time.sleep(2.5); key("super", 1.2); write("openterm", 1.5); shot("search")
key("enter", .5)
check("the search starts the installed one", until(lambda: [os.path.realpath(it[1]) for it in running()], 15), [os.path.realpath(usr + "/lib/openterm2/openterm2-gtk4")])
time.sleep(2); write("echo typed > ~/typed\n")
check("and it has the keyboard", until(lambda: lines(home + "/typed"), 6), "typed")
shot("started")
for it, _ in running(): os.kill(it, 15)
check("and ends", until(lambda: not running(), 6), True)
sys.exit(gnome_driver.failed)
