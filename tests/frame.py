"""Tabs in the title bar: the compact and the minimal look in GNOME. tests/gnome.sh runs this."""
from gnome_driver import *
import gnome_driver, json
home, look = os.environ["HOME"], os.environ.get("THEME", "mine")
def file(name): return until(lambda: lines(f"{home}/{name}"), 5)
def it2(method, params={}):
    socket = until(lambda: [f"{os.environ['XDG_RUNTIME_DIR']}/openterm2/{it}" for it in os.listdir(os.environ["XDG_RUNTIME_DIR"] + "/openterm2") if it.endswith(".sock")])[0]
    done = subprocess.run([sys.executable, os.environ["OT_USR"] + "/share/openterm2/utilities/it2", "call", method, json.dumps(params)], capture_output=True, text=True, env={**os.environ, "OPENTERM2_SOCKET": socket})
    return done.stdout.strip() or done.stderr.strip()
def rows():
    name = f"rows{rows.count}"; rows.count += 1
    write(f"clear; tput lines > ~/{name}\n")
    return int(file(name) or 0)
rows.count = 0
config = os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"
os.makedirs(os.path.dirname(config), exist_ok=True)
def settings(text):
    with open(config, "w") as out: out.write(text)
    time.sleep(.9)

time.sleep(2.5); settings(""); click(1066, 60); key("esc", .5)
app = App("--folder=/usr/share")
key("ctrl+shift+t", .8); key("super+up", 1)
regular = rows(); shot(f"{look}-regular")
settings("title_bar = compact\n"); compact = rows(); shot(f"{look}-compact")
print("rows", regular, compact)
check("the tabs are in the title bar, and there is room for more rows", compact > regular, True)
settings("title_bar = minimal\nbackground = #1d2b3a\nforeground = #e0e6ea\n"); rows(); shot(f"{look}-minimal")
settings("title_bar = compact\ntab_bar_place = bottom\n"); rows(); shot(f"{look}-below")
settings("tab_bar_place = bottom\n"); rows(); shot(f"{look}-regular-below")
settings("title_bar = compact\n"); key("super+down", 1)
key("ctrl+shift+t", 1); write("cd /etc; clear\n"); shot(f"{look}-window")
key("alt+1", .4); write("pwd > ~/a\n"); check("the keyboard shows a tab", file("a"), "/usr/share")
click(*app.at(-330, 24), settle=.6); write("pwd > ~/b\n"); check("a click on a tab in the title bar shows it", file("b"), "/etc")
print(it2("menu.select", {"item": "Edit Window Title…"})); time.sleep(.5); write("Servers"); key("enter", .8); shot(f"{look}-named")
write("exit\n"); time.sleep(.6); write("exit\n"); time.sleep(1); shot(f"{look}-single")
write("echo still > ~/c\n"); check("one tab is left, and has the keyboard", file("c"), "still")
key("ctrl+shift+t", .8); key("f11", 1); shot(f"{look}-full"); full = rows(); key("f11", 1)
settings("title_bar = compact\ntabs_in_full = no\n"); key("f11", 1); bare = rows(); shot(f"{look}-full-bare"); key("f11", 1)
check("full screen has the tabs, or not", bare > full, True)
settings("title_bar = regular\n"); key("ctrl+shift+n", 1); usual = rows()
settings("window_style = bare\ntitle_bar = compact\n"); key("ctrl+shift+n", 1); own = rows(); shot(f"{look}-bare")
print("rows", usual, own); check("a profile's window can be without a title bar, and has more rows", own > usual, True)
key("ctrl+shift+t", .8); shot(f"{look}-bare-tabs")
check("still running", app.runs(), True)
problems = [it for it in app.log().splitlines() if ("CRITICAL" in it or "WARNING" in it) and "frame_timings" not in it and "file monitor" not in it]
check("no complaints from GTK", problems, [])
app.stop(); sys.exit(gnome_driver.failed)
