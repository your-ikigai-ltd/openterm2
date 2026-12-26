"""What scripts can do with panels, the status bar, sizes and tmux, and the lock of the screen. tests/gnome.sh tests/api.py."""
from gnome_driver import *
import gnome_driver, glob, http.server, json, subprocess, threading
UI = os.environ.get("OPENTERM2_UI", "gtk4")
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
conf = os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"
asked = []
class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        asked.append(self.path); self.send_response(200); self.send_header("Content-Type", "text/html"); self.end_headers()
        self.wfile.write(b"<body style='background:#603060;color:white;font:16px sans-serif'><h3>A tool</h3>of a script")
    def log_message(self, *it): pass
site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
threading.Thread(target=site.serve_forever, daemon=True).start()
def call(name, /, **params):
    sock = glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock")[0]
    it = subprocess.run(["python3", f"{root}/utilities/it2", "call", name, json.dumps(params)], env={**os.environ, "OPENTERM2_SOCKET": sock}, capture_output=True, text=True, timeout=15)
    return json.loads(it.stdout or "{}") if it.returncode == 0 else it.stderr
def menu(what): return call("menu.select", item=what)
def walk(node): return [node["session"]] if "session" in node else [s for it in node["children"] for s in walk(it)]
def tabs(): return [t for w in call("app.list")["windows"] for t in w["tabs"]]
def color(name, x, y):
    from PIL import Image
    shot(name); return "#%02x%02x%02x" % Image.open(f"{OUT}/{name}.png").convert("RGB").getpixel((x, y))
def has_color(name, wanted):
    from PIL import Image
    shot(name); return wanted in {"#%02x%02x%02x" % it for it in Image.open(f"{OUT}/{name}.png").convert("RGB").resize((400, 250), 0).getdata()}

time.sleep(2.0); click(1066, 60); key("esc", .4)
app = App("--folder=/usr/share")
until(lambda: glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock"), 5); time.sleep(.6)
menu("Split Vertically with Current Profile"); time.sleep(.6)
one, two = walk(tabs()[0]["root"])
total = one["columns"] + two["columns"]
call("tab.set_sizes", tab=tabs()[0]["id"], sizes={one["id"]: {"columns": 30, "rows": 24}, two["id"]: {"columns": total - 30, "rows": 24}}); time.sleep(.5)
new = [it["columns"] for it in walk(tabs()[0]["root"])]
check("panes get their sizes", abs(new[0] - 30) <= 2 and sum(new) == total, True)
check("a tool is taken", call("tool.register", id="mine", name="Mine", url=f"http://127.0.0.1:{site.server_port}/tool"), {})
check("its page is loaded", bool(until(lambda: "/tool" in asked, 10)), UI.startswith("gtk"))
if UI.startswith("gtk"): check("and shows in the toolbelt", bool(until(lambda: has_color("api-tool", "#603060"), 8)), True)
check("a popover", call("status_bar.popover", id="x", session=one["id"], html="<body style='background:#207020;color:white'>hello", width=240, height=120), {})
if UI.startswith("gtk"): check("shows its page", bool(until(lambda: has_color("api-popover", "#207020"), 8)), True)
write("echo first > ~/first\n"); check("the terminal keeps the keyboard", until(lambda: lines(os.environ["HOME"] + "/first"), 4), "first")
key("esc", .5)
if UI.startswith("gtk"): check("Escape closes it", bool(until(lambda: not has_color("api-popover", "#207020"), 4)), True)
write("echo second > ~/second\n"); check("and doesn't reach the shell", until(lambda: lines(os.environ["HOME"] + "/second"), 4), "second")
check("a number on a component", call("status_bar.set_unread", id="x", count=3), {})
check("a tool without an address is refused", "needs an id and a url" in str(call("tool.register", id="bad")), True)

def picture(name):
    from PIL import Image
    shot(name); return Image.open(f"{OUT}/{name}.png").convert("RGB").crop((560, 300, 1000, 700)).tobytes()
bare = picture("api-bare"); menu("Password Manager")
check("the passwords show", bool(until(lambda: picture("api-passwords") != bare, 5)), True)
time.sleep(.8); write("x", .3)  # This goes to its search field, and not to the shell.
subprocess.run(["gdbus", "emit", "--session", "--object-path", "/org/gnome/ScreenSaver", "--signal", "org.gnome.ScreenSaver.ActiveChanged", "true"])
check("a locked screen closes them", bool(until(lambda: picture("api-locked") == bare, 5)), True)
write("echo locked > ~/locked\n"); check("and the terminal has the keyboard again", until(lambda: lines(os.environ["HOME"] + "/locked"), 4), "locked")
print("\n".join(it for it in app.log().splitlines() if "CRITICAL" in it or "panicked" in it)[:1500])
check("still running", app.runs(), True)
app.stop()
sys.exit(gnome_driver.failed)
