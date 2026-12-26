"""Whether letters are as sharp on the screen as the core draws them, at scales that laptops have. tests/gnome.sh runs this."""
import ctypes as C, select
from gnome_driver import *
import gnome_driver
from PIL import Image, ImageChops

class Drawn(C.Structure): _fields_ = [("pixels", C.c_void_p), ("width", C.c_int), ("height", C.c_int), ("top", C.c_int), ("bottom", C.c_int)]
lib = C.CDLL(os.path.dirname(os.path.abspath(__file__)) + "/../build/libopenterm2.so")
HOST = C.CFUNCTYPE(None, C.c_void_p, C.c_int, C.c_uint64, C.c_int64, C.c_int64, C.c_char_p, C.c_size_t)
lib.ot_start.restype, lib.ot_draw.restype = C.c_void_p, C.c_bool
lib.ot_open.argtypes, lib.ot_ready.argtypes = [C.c_void_p], [C.c_void_p, C.c_int]
lib.ot_resize.argtypes = [C.c_void_p, C.c_uint64, C.c_int, C.c_int, C.c_double]
lib.ot_draw.argtypes = [C.c_void_p, C.c_uint64, C.POINTER(Drawn)]
arguments = ["--set=columns=60", "--set=rows=12", "--set=size=14.5", "--set=font=DejaVu Sans Mono", "--set=appearance=dark", "-e", "sh", "-c",
    "ls --color=always /; printf '\\033[?25l'; sleep 60"]

def drawn_alone(scale):
    windows, ready = [], set()
    def asked(data, request, window, a, b, text, length):
        if request == 0: (ready.add if b else ready.discard)(a)
        if request == 3: windows.append((window, a, b))
    host = HOST(asked)
    ot = lib.ot_start(host, None, len(arguments) + 1, (C.c_char_p * (len(arguments) + 1))(b"openterm2", *[it.encode() for it in arguments]), False)
    lib.ot_open(ot)
    lib.ot_resize(ot, *windows[0], scale)
    for _ in range(15):
        for fd in select.select(list(ready), [], [], .05)[0]: lib.ot_ready(ot, fd)
    it = Drawn(); lib.ot_draw(ot, windows[0][0], C.byref(it))
    return Image.frombuffer("RGBA", (it.width, it.height), C.string_at(it.pixels, it.width * it.height * 4), "raw", "BGRA", 0, 1).convert("RGB")

def is_on(screen, part):
    """Whether this part is anywhere on the screen, pixel for pixel."""
    whole, piece, stride = screen.tobytes(), part.tobytes(), screen.width * 3
    row = part.height // 3  # One that has letters.
    line, at = piece[row * part.width * 3:(row + 1) * part.width * 3], -1
    while (at := whole.find(line, at + 1)) >= 0:
        if at % 3: continue
        x, y = at % stride // 3, at // stride - row
        if x + part.width <= screen.width and not ImageChops.difference(part, screen.crop((x, y, x + part.width, y + part.height))).getbbox(): return True
    return False

time.sleep(2.5); click(1066, 60); key("esc", .5)
DISPLAY = "org.gnome.Mutter.DisplayConfig"
for wanted in (1, 1.25, 1.333, 2):
    serial, monitors, _, _ = call(DISPLAY, "/org/gnome/Mutter/DisplayConfig", DISPLAY, "GetCurrentState").unpack()
    (connector, *_), modes, _ = monitors[0]
    scale = min(modes[0][5], key=lambda it: abs(it - wanted))
    call(DISPLAY, "/org/gnome/Mutter/DisplayConfig", DISPLAY, "ApplyMonitorsConfig", GLib.Variant("(uua(iiduba(ssa{sv}))a{sv})",
        (serial, 1, [(0, 0, scale, 0, True, [(connector, modes[0][0], {})])], {})))
    time.sleep(1)
    app = App(*arguments); shot("sharp"); app.stop()
    check(f"letters are sharp at {scale:.2f}", is_on(Image.open(OUT + "/sharp.png").convert("RGB"), drawn_alone(scale).crop((4, 14, 300, 60))), True)
# Not from the very edge, where some themes draw a line or a shadow.
sys.exit(gnome_driver.failed)
