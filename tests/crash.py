"""A crash: the shells and their programs go on, and the next openTerm2 has them again. tests/gnome.sh tests/crash.py runs this."""
from gnome_driver import *
import gnome_driver, glob, json, signal, subprocess
UI = os.environ.get("OPENTERM2_UI", "gtk4")
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
home = os.environ["HOME"]
def socks(): return glob.glob(os.environ["XDG_RUNTIME_DIR"] + "/openterm2/*.sock")
def call(app, name, **params):
    sock = [it for it in socks() if str(app.process.pid) in it][0]
    it = subprocess.run(["python3", f"{root}/utilities/it2", "call", name, json.dumps(params)], env={**os.environ, "OPENTERM2_SOCKET": sock}, capture_output=True, text=True, timeout=15)
    return json.loads(it.stdout or "{}") if it.returncode == 0 else it.stderr
def walk(node): return [node["session"]] if "session" in node else [s for it in node["children"] for s in walk(it)]
def shells(app): return sorted(s["pid"] for w in call(app, "app.list")["windows"] for t in w["tabs"] for s in walk(t["root"]))
def alive(pid): return os.path.exists(f"/proc/{pid}")
def keeper(): return subprocess.run(["pgrep", "-f", f"openterm2-keeper {os.environ['XDG_RUNTIME_DIR']}"], capture_output=True, text=True).stdout.split()
def file(name): return until(lambda: lines(f"{home}/{name}"), 4)

time.sleep(2.0); click(1066, 60); key("esc", .4)
app = App("--folder=/usr/share"); until(lambda: any(str(app.process.pid) in it for it in socks()), 5); time.sleep(.5)
write("kept=yes; echo a line from before\n", .5)
call(app, "menu.select", item="Split Vertically with Current Profile"); time.sleep(.6)
write("for it in $(seq 400); do echo $it > ~/counter; sleep .2; done\n", .8)
old = shells(app)
check("two shells and a keeper", (len(old), len(keeper())), (2, 1))
until(lambda: glob.glob(f"{home}/.local/state/openterm2/windows-*") or glob.glob(os.environ.get("XDG_STATE_HOME", "/x") + "/openterm2/windows-*"), 25)
time.sleep(1); shot("crash-before")
app.process.send_signal(signal.SIGKILL); app.process.wait()
first = int(file("counter")); time.sleep(1)
check("the shells are still there", [alive(it) for it in old], [True, True])
check("and what runs in them goes on", int(file("counter")) > first, True)

again = App("--folder=/usr/share"); until(lambda: any(str(again.process.pid) in it for it in socks()), 5); time.sleep(1.2); shot("crash-after")
check("the next one has the same shells", shells(again), old)
second = int(file("counter")); time.sleep(.8)
check("the program still runs", int(file("counter")) > second, True)
key("ctrl+c", .4); write("echo typed > ~/typed\n"); check("and can be stopped and typed to", file("typed"), "typed")
click(500, 600, settle=.4); write("echo $kept > ~/kept\n"); check("the other shell remembers its variable", file("kept"), "yes")
again.process.send_signal(signal.SIGTERM); again.process.wait()
check("a normal end takes the shells along", bool(until(lambda: not any(alive(it) for it in old), 6)), True)
last = App("--folder=/usr/share"); until(lambda: any(str(last.process.pid) in it for it in socks()), 5); time.sleep(.6)
check("and nothing comes back after that", len(shells(last)), 1)
last.stop()
check("the keeper ends when nobody needs it", bool(until(lambda: not keeper(), 16)), True)
sys.exit(gnome_driver.failed)
