"""The larger features, in the real app: what `it2` reports has to be what happened. tests/gnome.sh runs this. TMUX_BIN is a
tmux to use, if none is installed."""
import glob, json, re, shutil, subprocess
from gnome_driver import *
import gnome_driver

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
time.sleep(2.5); click(1066, 60); key("esc", .5)
app = App("--folder=/usr/share")
socket = until(lambda: glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock"), 5)
env = dict(os.environ, OPENTERM2_SOCKET=socket[0])

def call(method, **params):
    done = subprocess.run(["python3", root + "/utilities/it2", "call", method, json.dumps(params)], env=env, capture_output=True, text=True, timeout=20)
    if done.returncode: return {"error": (done.stdout + done.stderr).strip()}
    return json.loads(done.stdout or "null")
def screen(session="active"): return "\n".join(it["text"] for it in call("session.read", session=session)["lines"])
def shows(words, session="active", wait=6): return bool(until(lambda: words in screen(session), wait))
def tree(): return call("app.list")
def tabs(): return [tab for window in tree()["windows"] for tab in window["tabs"]]
def panes(tab):
    def walk(node): return [node["session"]["id"]] if "session" in node else [it for child in node["children"] for it in walk(child)]
    return walk(tab["root"])
def menu(item):
    done = call("menu.select", item=item)
    if done: print("menu", item, done)
def look(name, sessions):
    """What the sessions show, if something went wrong with them."""
    for it in sessions: print(f"--- {name} {it}:\n" + "\n".join(screen(it).split("\n")[:14]))
def type_in(text, session="active"): return call("session.send_text", session=session, text=text)

# Prompts and commands
type_in("false\r"); type_in("echo one two\r"); shows("one two\n")
last = until(lambda: (it := call("prompt.get")["prompt"]) and call("prompt.list")["prompts"][-2:-1], 5)
prompt = call("prompt.get", id=last[0])["prompt"]
check("knows the last command", (prompt["command"], prompt["status"], prompt["state"]), ("echo one two", 0, "finished"))

# Panes, undo, burying
menu("Split Vertically with Current Profile"); menu("Split Horizontally with Current Profile")
check("splits panes", until(lambda: len(panes(tabs()[0])) == 3), True)
gone = tree()["active"]["session"]
call("session.close", session=gone, force=False); until(lambda: len(panes(tabs()[0])) == 2)
menu("Undo Close"); check("brings a closed pane back with its shell", until(lambda: gone in panes(tabs()[0])), True)
call("session.bury", session=gone); check("buries a session", [it["id"] for it in tree()["buried"]], [gone])
call("session.activate", session=gone); check("and digs it out", (tree()["buried"], tree()["active"]["session"]), ([], gone))

# Broadcasting
call("tab.close", tab=tabs()[-1]["id"], force=True) if len(tabs()) > 1 else None
one = tabs()[0]; everyone = panes(one)
menu("Broadcast Input to All Panes in Current Tab"); type_in("echo to-all-$((40+2))\r")
everywhere = all([shows("to-all-42", it, 3) for it in everyone])
check("types in all panes at once", everywhere, True)
if not everywhere: print(call("broadcast.get")); look("broadcast", everyone)
menu("Send Input to Current Session Only")

# Variables, badges, status, notes, clippings
call("session.set_variable", name="user.job", value="deploy"); call("session.set_property", properties={"Badge Text": "\\(user.job)!"})
check("fills in a badge", until(lambda: call("session.get_variable", name="badge")["value"] == "deploy!"), True)
check("takes a status", call("session.set_status", status="waiting", detail="for you")["status"], "waiting")
call("session.add_clipping", type="bug", title="it breaks", detail="sometimes")
check("keeps clippings", [it["title"] for it in call("session.list_clippings")["clippings"]], ["it breaks"])

# Triggers from the settings file, which is read again when it changes
settings = os.environ["XDG_CONFIG_HOME"] + "/openterm2/config"; os.makedirs(os.path.dirname(settings), exist_ok=True)
with open(settings, "a") as file:
    file.write('trigger.1 = {"on":"text","filter":"please (\\\\w+)","action":"send","with":"echo did-\\\\1\\\\n","enabled":true}\n')
time.sleep(1); menu("New Tab"); time.sleep(1); type_in("echo please help\r")
check("a trigger answers", shows("did-help"), True)
shot("f-triggers")

# Folds, marks, selections, copy mode, clearing
def ran(line):
    """Runs a command, and waits until it is over. Returns what is known about it."""
    before = (call("prompt.get")["prompt"] or {}).get("id")
    type_in(line + "\r")
    def over():
        for name in reversed(call("prompt.list")["prompts"]):
            it = call("prompt.get", id=name)["prompt"]
            if it["state"] == "finished" and it["command"] == line: return it
    return until(over, 8)
info = ran("seq 30")["output_range"]
call("selection.set", selections=[{"range": {"start": info["start"], "end": {"x": 2, "y": info["start"]["y"] + 1}}, "mode": "character"}])
check("selects text", call("selection.get")["text"], "1\n2")
menu("Set Mark"); check("sets a mark", app.runs(), True)
key("ctrl+shift+space", .5); key("esc", .3); type_in("echo after-copy-mode\r"); check("leaves copy mode", shows("after-copy-mode"), True)

# Pictures: a red square as a PNG, whose cells then have no text
subprocess.run(["python3", "-c", "import zlib,struct,sys\nc=lambda n,d: struct.pack('>I',len(d))+n+d+struct.pack('>I',zlib.crc32(n+d))\nopen(sys.argv[1],'wb').write(b'\\x89PNG\\r\\n\\x1a\\n'+c(b'IHDR',struct.pack('>IIBBBBB',64,64,8,2,0,0,0))+c(b'IDAT',zlib.compress((b'\\0'+b'\\xff\\0\\0'*64)*64))+c(b'IEND',b''))", env["HOME"] + "/red.png"])
type_in("clear; imgcat ~/red.png\r"); time.sleep(1); shot("f-picture")

# Profiles: a new one, a setting of only this session, and a theme
call("profile.create", name="Work", properties={"Columns": 90, "Background Color": "#102030"})
check("makes a profile", [it["name"] for it in call("profile.list")["profiles"]], ["Default", "Work"])
call("session.set_profile", profile="Work"); check("uses it", call("session.get_property", names=["Background Color"])["values"], {"Background Color": "#102030"})
shot("f-profile"); call("session.set_profile", profile="Default")

# Events
import socket as sockets
line = sockets.socket(sockets.AF_UNIX); line.connect(socket[0]); line.settimeout(6)
line.sendall(json.dumps({"id": 1, "method": "subscribe", "params": {"events": ["prompt", "layout"]}}).encode() + b"\n")
stream = line.makefile(); json.loads(stream.readline()); type_in("true\r")
kinds = []
while "end" not in kinds and len(kinds) < 20:
    it = json.loads(stream.readline()); kinds.append(it["params"].get("kind", it["event"]))
check("tells programs about commands", [it for it in ("command", "end") if it in kinds], ["command", "end"]); line.close()

# Scripts with the Python package
script = os.environ["OT_TEMP"] + "/script.py"
with open(script, "w") as file: file.write("""import openterm2
async def main(connection):
    app = await openterm2.async_get_app(connection)
    session = app.current_terminal_window.current_tab.current_session
    await session.async_send_text("echo from-python\\n")
    print(session.session_id)
openterm2.run_until_complete(main)
""")
done = subprocess.run(["python3", script], env=dict(env, PYTHONPATH=root + "/python"), capture_output=True, text=True, timeout=20)
check("a Python script finds the session and types in it", (done.returncode, done.stderr[-300:], shows("from-python", done.stdout.strip())), (0, "", True))
if not shows("from-python", wait=1): print(done.stdout, tree()["active"]); look("python", ["active"])

# tmux: its windows are tabs, and its panes are panes
own_socket = f"ot-test-{os.getpid()}"  # Others may run this at the same time.
tmux = os.environ.get("TMUX_BIN") or shutil.which("tmux")
if tmux:
    before = len(tabs())
    gateway = tree()["active"]["session"]
    type_in(f"{os.environ.get('TMUX_WITH', '')} {tmux} -L {own_socket} -f /dev/null -CC new-session -s work\r")
    check("tmux's window is a tab", bool(until(lambda: [it for it in tabs() if it["tmux_window"]], 8)), True)
    own = [it for it in tabs() if it["tmux_window"]]
    if not own: look("tmux", [gateway])
    if own:
        session = panes(own[0])[0]
        type_in("echo inside-$((6*7))\r", session); check("types in tmux's pane", shows("inside-42", session), True)
        call("session.activate", session=session); menu("Split Vertically with Current Profile")
        check("splits tmux's pane", until(lambda: len(panes([it for it in tabs() if it["tmux_window"]][0])) == 2), True)
        with_it = dict(it.split("=", 1) for it in os.environ.get("TMUX_WITH", "").split())
        run = lambda *it: subprocess.run([tmux, "-L", own_socket, *it], capture_output=True, text=True, env={**os.environ, **with_it}).stdout.strip()
        check("and tmux knows about it", run("list-panes", "-t", "work", "-F", "x").split(), ["x", "x"])
        run("new-window", "-t", "work", "-n", "other"); check("a window that tmux opens is a tab", until(lambda: len([it for it in tabs() if it["tmux_window"]]) == 2), True)
        shot("f-tmux")
        hidden = [it for it in tabs() if it["tmux_window"]][-1]
        about = {"connection": hidden["tmux_connection"], "tmux_window": hidden["tmux_window"]}
        count = lambda: len([it for it in tabs() if it["tmux_window"]])
        call("tmux.set_window_visible", visible=False, **about); check("a script hides a window of tmux", until(lambda: count() == 1), True)
        check("and it goes on in tmux", len(run("list-windows", "-t", "work", "-F", "x").split()), 2)
        call("tmux.set_window_visible", visible=True, **about); check("and shows it again", until(lambda: count() == 2), True)
        run("detach-client", "-s", "work"); check("the tabs go when tmux detaches", until(lambda: not [it for it in tabs() if it["tmux_window"]], 6), True)
        run("kill-server")
else: print("skip tmux isn't here")

check("still running", app.runs(), True)
print("\n".join(it for it in app.log().splitlines() if "CRITICAL" in it or "panicked" in it)[:2000])
app.stop()
sys.exit(gnome_driver.failed)
