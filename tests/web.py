"""Pages of the web in a pane, from a small server of our own, so that nothing leaves this computer.
tests/gnome.sh tests/web.py runs this."""
from gnome_driver import *
import gnome_driver, glob, http.server, json, subprocess, threading
UI = os.environ.get("OPENTERM2_UI", "gtk4")
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
conf = os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"
asked = []
class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        asked.append(self.path)
        name = self.path.strip("/") or "First"
        if name == "Login":
            body = b"<!doctype html><title>Login page</title><form><input type=text name=user><input type=password name=secret></form>"
            self.send_response(200); self.send_header("Content-Type", "text/html"); self.end_headers(); return self.wfile.write(body)
        if name == "Long":
            text = "<p>" + "Some words about nothing in particular. " * 12 + "</p>"
            body = f"<!doctype html><title>Long page</title><nav>menu menu menu</nav><article>{text * 4}</article><aside>buy this</aside><img src='http://localhost:{site.server_port}/ad.png'><img src='http://127.0.0.2:{other.server_port}/fine.png'>".encode()
            self.send_response(200); self.send_header("Content-Type", "text/html"); self.end_headers(); return self.wfile.write(body)
        body = f"""<!doctype html><title>{name} page</title><body style="background:#305030;color:white;font:20px sans-serif">
<h1>{name}</h1><p><a href="/Second" style="color:#ffd060">a link to the second page</a></p><p>needle in a haystack</p>""".encode()
        self.send_response(200); self.send_header("Content-Type", "text/html"); self.end_headers(); self.wfile.write(body)
    def log_message(self, *it): pass
site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
threading.Thread(target=site.serve_forever, daemon=True).start()
# To the browser these are other sites: localhost, which is on the list of blocked ones, and 127.0.0.2, which isn't.
other = http.server.ThreadingHTTPServer(("127.0.0.2", 0), Site)
threading.Thread(target=other.serve_forever, daemon=True).start()
base = f"http://127.0.0.1:{site.server_port}"
def call(name, **params):
    sock = glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock")[0]
    it = subprocess.run(["python3", f"{root}/utilities/it2", "call", name, json.dumps(params)], env={**os.environ, "OPENTERM2_SOCKET": sock}, capture_output=True, text=True, timeout=15)
    return json.loads(it.stdout or "{}") if it.returncode == 0 else it.stderr
def menu(what): return call("menu.select", item=what)
def sessions(): return [it for w in call("app.list")["windows"] for t in w["tabs"] for it in [t]]
def titles(): return json.dumps(call("app.list"))
def has(title): return bool(until(lambda: title in titles(), 8))

os.makedirs(os.path.dirname(conf), exist_ok=True)
with open(os.path.dirname(conf) + "/blocked-sites", "w") as out: out.write("localhost\n")
with open(conf, "a") as out: out.write(f"web_scripts = yes\n\n[Pages]\nstart = web\nurl = {base}/First\n")
time.sleep(2.0); click(1066, 60); key("esc", .4)
app = App("--folder=/usr/share")
until(lambda: glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock"), 5); time.sleep(.6)
def pages(): return [s for w in call("app.list")["windows"] for t in w["tabs"] for s in walk(t["root"]) if s["profile"] == "Pages"]
def walk(node): return [node["session"]] if "session" in node else [s for it in node["children"] for s in walk(it)]
def script(code, at=0): return call("session.eval_javascript", session=pages()[at]["id"], javascript=code)
menu("Pages")
check("the page is loaded", bool(until(lambda: "/First" in asked, 10)), True)
check("the tab has its title", has("First page"), True)
time.sleep(.8); shot("web-page")
check("a script reads the page", script("return document.querySelector('h1').textContent"), {"value": "First"})
check("one that fails says why", "nothing" in str(script("return nothing.at.all")), True)
where = script("const it = document.querySelector('a').getBoundingClientRect(); return [it.x + it.width / 2, it.y + it.height / 2, innerWidth, innerHeight]")["value"]
# The page fills the window under its bars, down to the lower right corner.
left, top = 1295 - where[2], 846 - where[3]
link = (int(left + where[0]), int(top + where[1]))
click(*link, settle=.6); check("a click follows a link", has("Second page"), True)
menu("Back"); check("back", has("First page"), True)
press("ctrl"); click(*link, settle=.4); release("ctrl")
check("with Control it opens a tab", bool(until(lambda: len(pages()) == 2, 5)), True)
time.sleep(.6); shot("web-tab"); menu("Close"); check("which closes", bool(until(lambda: len(pages()) == 1, 5)), True)
press("ctrl"); press("shift"); click(*link, settle=.4); release("shift"); release("ctrl")
check("with Shift too, a pane beside it", bool(until(lambda: len(pages()) == 2, 5)), True)
time.sleep(.8); shot("web-beside"); menu("Close"); until(lambda: len(pages()) == 1, 5)
key("ctrl+l", .5); write(f"127.0.0.1:{site.server_port}/Typed\n", .6); check("an address that is typed", has("Typed page"), True)
menu("Find…"); write("needle", .6); shot("web-find"); key("esc", .4)
menu("Make Text Bigger"); check("larger text", bool(until(lambda: script("return innerWidth")["value"] < where[2], 4)), True)
menu("History"); time.sleep(.6); shot("web-history"); write("second", .5); key("enter", .6); check("a page from the history", has("Second page"), True)
call("session.load_url", session=pages()[0]["id"], url=f"{base}/Login"); has("Login page")
# What the password manager does with a chosen account, without a keyring in the test.
source = open(f"{root}/src/web.rt").read(); fill = source.split('const FILL: &str = r#"')[1].split('"#;')[0]; reader = source.split('const READER: &str = r#"')[1].split('"#;')[0]
check("fills in a form", script('const user = "kim", password = "p\\"w";' + fill), {"value": True})
check("with name and password", script("const it = document.forms[0]; return [it.user.value, it.secret.value]"), {"value": ["kim", 'p"w']})
call("session.load_url", session=pages()[0]["id"], url=f"{base}/Long"); has("Long page"); time.sleep(.5)
check("other sites are loaded", bool(until(lambda: "/fine.png" in asked, 5)), True)
check("but not a blocked one", "/ad.png" in asked, False)
menu("Bookmark This Page"); menu("Reading View")
check("the reading view has the text", bool(until(lambda: script("const it = document.getElementById('ot-reader'); return it ? it.innerText.includes('nothing in particular') : false") == {"value": True}, 5)), True)
check("and nothing around it", script("return [document.querySelectorAll('nav, aside').length, document.querySelectorAll('#ot-reader p').length]"), {"value": [0, 4]})
check("the page keeps its title", script("return document.title"), {"value": "Long page"})
check("and is dark like the desktop", script("return getComputedStyle(document.body).backgroundColor !== 'rgb(255, 255, 255)'"), {"value": True})
shot("web-reader")
menu("History"); time.sleep(.6); shot("web-bookmarks"); key("esc", .4)
check("the bookmark is kept", "/Long\tLong page" in lines(os.path.dirname(conf) + "/bookmarks"), True)
menu("Show Toolbar"); time.sleep(.4); shot("web-bare")
print("\n".join(it for it in app.log().splitlines() if any(x in it for x in ("CRITICAL", "panicked", "bwrap", "WebKit", "WebProcess")))[:2000])
check("still running", app.runs(), True)
app.stop()
sys.exit(gnome_driver.failed)
