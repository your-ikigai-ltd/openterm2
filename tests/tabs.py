"""The keyboard goes through tabs: arrows, numbers, and Control with Tab. tests/gnome.sh runs this, for each OPENTERM2_UI."""
from gnome_driver import *
import gnome_driver
from PIL import Image, ImageChops
home, ui = os.environ["HOME"], os.environ.get("OPENTERM2_UI", "gtk4")
is_mac = ui == "cascabel"
def where(name):
    """The folder of the tab that has the keyboard."""
    where.count += 1
    write(f"pwd > ~/w{where.count}\n", .15)
    check(name[0], (until(lambda: lines(f"{home}/w{where.count}"), 4) or "").rsplit("/", 1)[-1], name[1])
where.count = 0
def differs(one, other): return sum(ImageChops.difference(*[Image.open(f"{OUT}/tabs-{ui}-{it}.png").convert("L").crop((400, 260, 1280, 800)) for it in (one, other)]).histogram()[12:]) > 15000

time.sleep(2.5); click(1066, 60); key("esc", .5)
app = App("--folder=/usr/share")
for folder in ("/etc", "/var", "/opt"):
    key("super+t" if is_mac else "ctrl+shift+t", .9); write(f"cd {folder}; clear\n", .3)
# The order is share, etc, var, opt, and opt is in front.
key("ctrl+shift+left"); where(("Control, Shift and Left: the tab before", "var"))
key("ctrl+shift+right"); where(("and Right: the next one", "opt"))
key("ctrl+shift+right"); where(("after the last comes the first", "share"))
key("ctrl+pgdn"); where(("Control and Page Down does it too", "etc"))
key("ctrl+pgup"); where(("and Page Up", "share"))
# GNOME has the logo key for itself, so tests/tabs.sh tries that one in Cascabel.
key("alt+3"); where(("a number", "var"))
# Lately used: var, share, etc, opt.
key("ctrl+tab"); where(("a tap on Control and Tab: the one from before", "share"))
key("ctrl+tab"); where(("and back again", "var"))
shot(f"tabs-{ui}-before"); press("ctrl"); key("tab", .7); shot(f"tabs-{ui}-list")
check("held, there is a list", differs("before", "list"), True)
key("tab", .3); shot(f"tabs-{ui}-second"); release("ctrl"); time.sleep(.4); where(("letting go turns to the chosen one", "etc"))
press("ctrl"); key("tab", .5); key("tab", .2); press("shift"); key("tab", .3); release("shift"); release("ctrl"); time.sleep(.4); where(("Shift goes backwards", "var"))
press("ctrl"); key("tab", .5); key("esc", .3); release("ctrl"); time.sleep(.3); where(("Escape stays", "var"))
press("ctrl"); key("tab", .5); key("down", .2); key("down", .2); release("ctrl"); time.sleep(.4); where(("arrows choose in the list", "opt"))
shot(f"tabs-{ui}-after"); check("and it is gone", differs("list", "after"), True)
check("still running", app.runs(), True)
app.stop(); sys.exit(gnome_driver.failed)
