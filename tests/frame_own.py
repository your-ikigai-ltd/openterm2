"""The title bar that the core draws, with GTK 3 and Qt: its buttons, its tabs, and how it moves and resizes the window.
tests/gnome.sh runs this, with OPENTERM2_UI."""
from gnome_driver import *
import gnome_driver, json
home, kit = os.environ["HOME"], os.environ["OPENTERM2_UI"]
def file(name): return until(lambda: lines(f"{home}/{name}"), 5)
def tabs():
    folder = os.environ["XDG_RUNTIME_DIR"] + "/openterm2"
    socket = [f"{folder}/{it}" for it in os.listdir(folder) if it.endswith(".sock")][0]
    done = subprocess.run([sys.executable, os.environ["OT_USR"] + "/share/openterm2/utilities/it2", "call", "app.list"], capture_output=True, text=True, env={**os.environ, "OPENTERM2_SOCKET": socket})
    return sum(len(it["tabs"]) for it in json.loads(done.stdout)["windows"])
def size():
    name = f"size{size.count}"; size.count += 1
    write(f"clear; stty size > ~/{name}\n")
    return [int(it) for it in (file(name) or "0 0").split()]
size.count = 0
config = os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"
os.makedirs(os.path.dirname(config), exist_ok=True)
def settings(text):
    with open(config, "w") as out: out.write(text)
    time.sleep(1.2)
CLOSE, MAXIMIZE, MENU = (-22, 18), (-54, 18), (-118, 18)

time.sleep(2.5); click(1066, 60); key("esc", .5); settings("title_bar = compact\n")
app = App("--folder=/usr/share"); time.sleep(.6)
first = size(); shot(f"{kit}-single")
key("ctrl+shift+t", 1); check("a second tab takes no room", size(), first); shot(f"{kit}-tabs")
move(*app.at(200, 18)); time.sleep(.2); click(*app.at(15, 18), settle=.8)
check("the cross of a tab closes it", tabs(), 1)
click(*app.at(*MENU), settle=.8); shot(f"{kit}-menu"); key("esc", .5)
click(*app.at(*MAXIMIZE), settle=1.2); large = size(); shot(f"{kit}-maximized")
check("the button makes the window larger", large[1] > first[1], True)
key("super+down", 1.2); check("and it can come back", size(), first)
x, y = app.at(300, 18); click(x, y, 2, settle=1.2); check("a double click on the bar does the same", size(), large)
key("super+down", 1.2); size()
drag(x, y, x + 120, y + 70, steps=12); time.sleep(.6); shot(f"{kit}-moved")
right, middle = app.at(-1, 200)
right, middle = right + 120 + (4 if kit == "gtk3" else 0), middle + 70
drag(right, middle, right + 150, middle, steps=12); time.sleep(.8); wider = size(); shot(f"{kit}-wider")
check("it moves with the bar, and its edge resizes it", wider[1] > first[1] and wider[0] == first[0], True)
settings("title_bar = minimal\nbackground = #1d2b3a\nforeground = #e0e6ea\n"); key("ctrl+shift+t", 1); shot(f"{kit}-minimal")
settings("title_bar = compact\ntab_bar_place = bottom\n"); size(); shot(f"{kit}-below")
settings("title_bar = regular\n"); shot(f"{kit}-regular"); check("it can go back to a regular one", size()[1] > 0, True)
settings("title_bar = compact\n"); check("and to this one again", size()[1] > 0, True); shot(f"{kit}-again")
key("f11", 1); size(); shot(f"{kit}-full"); key("f11", 1)
check("still running", app.runs(), True)
print("\n".join(it for it in app.log().splitlines() if ("CRITICAL" in it or "WARNING" in it or "rror" in it) and "wl_" not in it)[:1500])
app.stop(); sys.exit(gnome_driver.failed)
