"""Smaller things of the menus: parts of commands, duplicates, and the size of a window. tests/gnome.sh runs this."""
import json
source = open(__file__.replace("menus.py", "features.py")).read().split("# Prompts and commands")[0]
exec(source)
def copied(item):
    """What an entry copies. Looking at the clipboard takes the keyboard from the window for a moment, and GNOME only lets the
    window that has it copy something, so it gets that back first."""
    for _ in range(3):
        key("shift", .4); subprocess.run(["wl-copy", "nothing"], timeout=3); time.sleep(.4); key("shift", .3)
        menu(item); time.sleep(.4)
        got = subprocess.run(["wl-paste", "-n"], capture_output=True, text=True, timeout=3).stdout
        if got != "nothing": return got
    return ""
folder = lambda session: call("session.get_variable", session=session, name="path")

type_in("cd /var/log; clear\r"); type_in("echo one\r"); type_in("printf 'two\\nthree\\n'\r"); shows("three\n")
time.sleep(.5); menu("Select All"); time.sleep(.2)
got = copied("Only the Commands")
check("copies only the commands", [it for it in got.split("\n") if it][-2:], ["echo one", "printf 'two\\nthree\\n'"])
got = copied("Only Their Output")
check("copies only the output", ("one\ntwo\nthree" in got, "echo" in got, "$" in got), (True, False, False))
got = copied("Both, Without Prompts")
check("copies both without prompts", ("echo one\none\n" in got, "$" in got), (True, False))

first = tabs()[0]
menu("To a New Tab"); check("a duplicate in a tab", until(lambda: len(tabs()) == 2, 4), True)
time.sleep(.8); type_in("pwd\r"); check("it starts in the same folder", shows("/var/log\n"), True)
menu("To a Pane Beside It"); menu("To a Pane Below It")
check("and in panes", until(lambda: len(panes(tabs()[1])) == 3, 4), True)
menu("Previous Tab"); time.sleep(.3); menu("New Tab Beside This One")
check("a new tab comes beside this one", until(lambda: len(tabs()) == 3 and tabs()[0]["id"] == first["id"] and len(panes(tabs()[2])) == 3, 4), True)

def size(): return tuple(int(it) for it in app.said(".set_window_geometry(")[-1].split("(")[-1].rstrip(")").split(",")[2:])
before = size(); menu("Wider"); menu("Taller"); time.sleep(.6); larger = size()
check("the window gets larger", larger[0] > before[0] and larger[1] > before[1], True)
menu("Narrower"); menu("Shorter"); time.sleep(.6); check("and smaller", size()[0] < larger[0] and size()[1] < larger[1], True)
menu("Make Text Bigger"); menu("Wider"); time.sleep(.4); menu("Restore Sizes of Text and Window"); time.sleep(.6)
rows = len(call("session.read", session="active")["lines"]); check("back to its usual size", rows, 30)
menu("To a New Window"); check("a duplicate in a window", until(lambda: len(tree()["windows"]) == 2, 4), True)
time.sleep(.6); menu("Save Only This Window…"); time.sleep(.6); write("Mine\n", .8)
saved = until(lambda: open(os.environ["XDG_CONFIG_HOME"] + "/openterm2/arrangements/Mine").read(), 4) or ""
check("saves one window of two", saved.count("\nwindow ") + saved.startswith("window "), 1)
# Shortcuts on keys that are another sign with Shift.
key("esc", .3); menu("Taller"); menu("Taller"); time.sleep(.6); key("ctrl+shift+0", .8)
check("Control, Shift and 0 restore the size", len(call("session.read", session="active")["lines"]), 30)
key("ctrl+shift+dot", .8); check("Control, Shift and a dot open the composer", call("menu.state", item="Show Composer")["checked"], True)
menu("Show Composer"); time.sleep(.5)  # It has the keyboard while it is open.
count = len(tabs()); key("ctrl+shift+alt+t", 1); check("and with Alt, T opens a tab beside this one", len(tabs()), count + 1)
check("still running", app.runs(), True)
app.stop(); sys.exit(gnome_driver.failed)
