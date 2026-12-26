"""What openTerm2 has to do in GNOME. tests/gnome.sh runs this in a hidden GNOME Shell."""
from gnome_driver import *
import gnome_driver
look = os.environ.get("THEME", "mine") + os.environ.get("SCHEME", "").replace("prefer-", "-")
home = os.environ["HOME"]
def file(name): return until(lambda: lines(f"{home}/{name}"), 4)

time.sleep(2.5); click(1066, 60); key("esc", .5)
app = App("--folder=/usr/share")
check("GNOME knows the window as openterm2.desktop", bool(app.said('set_app_id("openterm2")')), True)
write("pwd > ~/a\n"); check("types in the shell", file("a"), "/usr/share")
shot(look + "-window")

# Themes have buttons of different widths, and the menu is beside them.
from PIL import Image, ImageChops
def opens(x):
    global menu
    menu = app.at(x, 24); click(*menu, settle=.8); shot(look + "-menu")
    both = [Image.open(f"{OUT}/{look}-{it}.png").convert("L").crop((400, 260, 1280, 800)) for it in ("window", "menu")]
    return sum(ImageChops.difference(*both).histogram()[9:]) > 20000
check("the menu opens", any(opens(it) for it in (-156, -137)), True); key("esc", .5)
write("echo menu > ~/b\n"); check("the keyboard goes back to the shell after the menu", file("b"), "menu")

write("clear; echo pick-me\n"); click(*app.at(40, 63), 2)
x, y = app.at(330, 300); move(x, y); button(True, 273); button(False, 273); time.sleep(.7); shot(look + "-context")
click(x + 40, y + 20, settle=.6); write("echo "); key("ctrl+shift+v", .4); write(" > ~/c\n")
check("copies from the menu of the right button", file("c"), "pick-me")

key("ctrl+shift+t", 1); write("cd /etc; echo two > ~/d\n"); check("opens a tab", file("d"), "two")
key("ctrl+shift+t", 1); write("cd /var; ls --color\n"); check("has three shells", until(lambda: app.shells() == 3), True)
shot(look + "-tabs")
first, last = app.at(150, 72), app.at(-150, 72)
click(*first, settle=.5); write("pwd > ~/e\n"); check("a click shows a tab", file("e"), "/usr/share")
drag(*first, *last, steps=20); time.sleep(.6); shot(look + "-moved")
write("echo here > ~/j\n"); check("the keyboard stays in the shell after a drag", file("j"), "here")
key("alt+1", .4); key("alt+3", .5); write("pwd > ~/f\n"); check("a dragged tab is in its new place", file("f"), "/usr/share")

drag(*last, last[0] - 200, last[1] + 420, steps=30); time.sleep(1); shot(look + "-dragged")
check("a tab dragged out has a window of its own", len(app.said(".get_toplevel(")), 2)
write("pwd > ~/i\n"); check("and still has its shell", file("i"), "/usr/share")
write("exit\n"); time.sleep(.8); check("the window goes with its last shell", app.shells(), 2)

key("ctrl+shift+d", .8); write("sleep 60\n"); key("ctrl+shift+w", .9); shot(look + "-question")
key("esc", .6); check("a question can be cancelled", app.shells(), 3)
key("ctrl+shift+w", .9); key("tab"); key("enter", .8); check("and closes the pane", until(lambda: app.shells() == 2), True)
write("echo still > ~/g\n"); check("the shell beside it has the keyboard", file("g"), "still")

write("clear; seq 300\n"); wheel(-5); shot(look + "-scrolled"); wheel(9)
key("ctrl+shift+f", .5); write("29"); shot(look + "-find"); key("esc")
key("f11", 1); shot(look + "-full"); key("f11", 1)
key("super+up", 1); write("clear; tput cols > ~/h\n"); check("fills the screen", int(file("h") or 0) > 150, True)
shot(look + "-maximized"); key("super+down", 1)
check("still running", app.runs(), True)
problems = [it for it in app.log().splitlines() if ("CRITICAL" in it or "WARNING" in it) and "frame_timings" not in it and "file monitor" not in it]  # About how the hidden screen keeps time, and too many desktops at once.
check("no complaints from GTK", problems, [])
app.stop()
sys.exit(gnome_driver.failed)
