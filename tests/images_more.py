#!/usr/bin/env python3
"""Writes images of many kinds, and beside each what it should look like: tests/images_more.py FOLDER [LARGE]

NAME.want has numbers of 32 bits: width, height, frames, loops, and how much may differ, on average in hundredths of a level
and at most. Then for each frame its time and its premultiplied ARGB pixels. What a number of ANY is doesn't matter. LARGE is
a file to write a JPEG of 12 megapixels to."""
import ctypes, io, random, struct, sys, zlib
from array import array
from concurrent.futures import ProcessPoolExecutor
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageOps
folder = sys.argv[1]
ANY = 0xffffffff

def shown(image):
    """The pixels as numbers. Premultiplying is exact, so it is done here and not by Pillow."""
    image = image.convert("RGBA")
    data = array("I", image.tobytes("raw", "BGRA"))
    if image.getextrema()[3][0] < 255:
        p = lambda v, a: (v * a + 127) // 255
        for i, v in enumerate(data):
            a = v >> 24
            if a < 255: data[i] = a << 24 | p(v >> 16 & 255, a) << 16 | p(v >> 8 & 255, a) << 8 | p(v & 255, a)
    return data.tobytes()

def want(name, data, frames, loops=1, mean=0, most=0):
    """`frames` are images with their times."""
    wide, tall = frames[0][1].size
    with open(f"{folder}/{name}", "wb") as file: file.write(data)
    with open(f"{folder}/{name}.want", "wb") as file:
        file.write(struct.pack("<6I", wide, tall, len(frames), loops, mean, most))
        for time, image in frames: file.write(struct.pack("<I", time) + shown(image))

def picture(size, seed=1, mode="RGB"):
    """Something with smooth parts, noise, edges and strong colours."""
    wide, tall = size
    rand = random.Random(seed)
    big = (max(wide, 16), max(tall, 16))
    parts = [Image.linear_gradient("L").rotate(90 * i).resize(big) for i in range(3)]
    noise = Image.frombytes("L", (32, 32), bytes(rand.randrange(256) for _ in range(1024))).resize(big, Image.BICUBIC)
    image = Image.merge("RGB", [ImageChops.blend(it, noise, 0.4) for it in parts])
    draw = ImageDraw.Draw(image)
    for _ in range(12):
        x, y, r = rand.randrange(big[0]), rand.randrange(big[1]), rand.randrange(2, max(3, big[0] // 4))
        color = tuple(rand.choice((0, 255, rand.randrange(256))) for _ in range(3))
        rand.choice((draw.ellipse, draw.rectangle))((x, y, x + r, y + r), fill=color)
        draw.line((x, 0, 0, y), fill=color)
    image = image.crop((0, 0, wide, tall))
    if mode == "RGBA":
        alpha = Image.radial_gradient("L").resize(big).crop((0, 0, wide, tall)).point(lambda v: max(0, min(255, 380 - 2 * v)))
        image.putalpha(alpha)
        return image
    return image.convert(mode)

def saved(image, kind, **options):
    file = io.BytesIO(); image.save(file, kind, **options); return file.getvalue()

def opened(data): return Image.open(io.BytesIO(data))

SIZES = [(1, 1), (2, 3), (7, 5), (8, 8), (9, 17), (16, 16), (33, 31), (127, 93)]

# ---- JPEG ----

def jpeg(name, data, mean=80, most=5):
    image = ImageOps.exif_transpose(opened(data))
    want(f"{name}.jpg", data, [(0, image.convert("RGB"))], 1, mean, most)

def pack_jpeg(size, planes, shapes, apart=False, wide_steps=False, restart=0, marker=b"", ids=None, padding=False):
    """A plain JPEG with any shape of its parts, which Pillow can't write. The codes for all symbols have the same length."""
    import math
    zigzag = sorted(range(64), key=lambda i: (i // 8 + i % 8, i // 8 if (i // 8 + i % 8) % 2 else i % 8))
    cosine = [[math.cos((2 * x + 1) * u * math.pi / 16) * (math.sqrt(1 / 8) if u == 0 else 0.5) for x in range(8)] for u in range(8)]
    most = (max(s[0] for s in shapes), max(s[1] for s in shapes))
    pieces = (-(-size[0] // (8 * most[0])), -(-size[1] // (8 * most[1])))
    step = 6
    first, rest = list(range(12)), [0] + [r << 4 | s for r in range(16) for s in range(1, 11)] + [0xf0]
    ids = ids or range(1, len(planes) + 1)
    blocks = []
    for plane, (across, down) in zip(planes, shapes):
        own = (-(-size[0] * across // most[0]), -(-size[1] * down // most[1]))
        small = plane.resize(own, Image.BOX)
        pixels, grid = small.load(), {}
        for by in range(pieces[1] * down):
            for bx in range(pieces[0] * across):
                block = [[pixels[min(bx * 8 + x, own[0] - 1), min(by * 8 + y, own[1] - 1)] - 128 for x in range(8)] for y in range(8)]
                half = [[sum(line[x] * cosine[u][x] for x in range(8)) for u in range(8)] for line in block]
                waves = [sum(half[y][u] * cosine[v][y] for y in range(8)) for v in range(8) for u in range(8)]
                grid[bx, by] = [max(-1023, min(1023, round(waves[i] / step))) for i in zigzag]
        blocks.append((grid, own))
    def scan(parts):
        out, bits, count = bytearray(), 0, 0
        def put(value, size):
            nonlocal bits, count
            bits = bits << size | value; count += size
            while count >= 8:
                byte = bits >> (count - 8) & 255; out.append(byte); count -= 8
                if byte == 255: out.append(0)
            bits &= (1 << count) - 1
        def number(value): return value.bit_length() if value >= 0 else (-value).bit_length()
        def end():
            nonlocal bits, count
            if count: put((1 << (8 - count)) - 1, 8 - count)
        before = [0] * len(planes)
        def block(part, at):
            values = blocks[part][0][at]
            change = values[0] - before[part]; before[part] = values[0]
            n = number(change); put(first.index(n), 4); put(change if change >= 0 else change + (1 << n) - 1, n)
            run = 0
            last = max([i for i in range(1, 64) if values[i]], default=0)
            for value in values[1:last + 1]:
                if not value: run += 1; continue
                while run > 15: put(rest.index(0xf0), 8); run -= 16
                n = number(value); put(rest.index(run << 4 | n), 8); put(value if value >= 0 else value + (1 << n) - 1, n); run = 0
            if last < 63: put(rest.index(0), 8)
        if len(parts) == 1:
            own = blocks[parts[0]][1]; wide, tall = -(-own[0] // 8), -(-own[1] // 8)
            units = [[(parts[0], (x, y))] for y in range(tall) for x in range(wide)]
        else:
            units = [[(p, (x * shapes[p][0] + i, y * shapes[p][1] + j)) for p in parts for j in range(shapes[p][1]) for i in range(shapes[p][0])]
                     for y in range(pieces[1]) for x in range(pieces[0])]
        for index, unit in enumerate(units):
            if restart and index and index % restart == 0:
                end(); out += bytes([0xff, 0xd0 + (index // restart - 1) % 8]); before = [0] * len(planes)
            for part, at in unit: block(part, at)
        end()
        return bytes(out)
    def segment(kind, body): return bytes([0xff, kind]) + struct.pack(">H", len(body) + 2) + body
    out = b"\xff\xd8" + marker
    out += segment(0xdb, bytes([0x10]) + struct.pack(">64H", *[step] * 64) if wide_steps else bytes([0]) + bytes([step] * 64))
    about = b"".join(bytes([i, a << 4 | d, 0]) for i, (a, d) in zip(ids, shapes))
    out += segment(0xc1 if wide_steps else 0xc0, struct.pack(">BHHB", 8, size[1], size[0], len(planes)) + about)
    codes = bytes([0]) + bytes([0, 0, 0, 12] + [0] * 12) + bytes(first)
    out += segment(0xc4, codes + bytes([0x10]) + bytes([0] * 7 + [len(rest)] + [0] * 8) + bytes(rest))
    if restart: out += segment(0xdd, struct.pack(">H", restart))
    for parts in [[i] for i in range(len(planes))] if apart else [list(range(len(planes)))]:
        # Any number of 0xff can come before a marker.
        out += (b"\xff" * 3 if padding else b"") + segment(0xda, bytes([len(parts)]) + b"".join(bytes([list(ids)[p], 0]) for p in parts) + bytes([0, 63, 0])) + scan(parts)
    return out + b"\xff\xd9"

def jpegs():
    for size in SIZES:
        at = f"{size[0]}x{size[1]}"
        for kind in (False, True):
            for sub in (0, 1, 2):
                data = saved(picture(size, 2), "JPEG", quality=85, subsampling=sub, progressive=kind)
                jpeg(f"plain-{at}-{sub}-{kind}", data)
            jpeg(f"gray-{at}-{kind}", saved(picture(size, 3, "L"), "JPEG", quality=85, progressive=kind))
            jpeg(f"cmyk-{at}-{kind}", saved(picture(size, 4, "CMYK"), "JPEG", quality=85, progressive=kind))
    size = (127, 93)
    for quality in (1, 10, 30, 60, 95, 100):
        for kind in (False, True): jpeg(f"quality-{quality}-{kind}", saved(picture(size, 5), "JPEG", quality=quality, progressive=kind, optimize=True))
    for blocks in (1, 3, 7):
        for kind in (False, True):
            for sub in (0, 2):
                jpeg(f"restart-{blocks}-{kind}-{sub}", saved(picture(size, 6), "JPEG", restart_marker_blocks=blocks, progressive=kind, subsampling=sub))
    jpeg("restart-rows", saved(picture(size, 6), "JPEG", restart_marker_rows=1))
    jpeg("rgb", saved(picture(size, 7), "JPEG", keep_rgb=True))
    # These colours are stored as brightness if one byte says so.
    data = saved(picture(size, 8, "CMYK"), "JPEG", quality=90)
    at = data.index(b"Adobe") + 11; assert data[at] == 0
    jpeg("ycck", data[:at] + b"\x02" + data[at + 1:])
    for turn in range(1, 9):
        for order, name in ("<", b"II"), (">", b"MM"):
            # A list of two things about the image, of which the second one is how it is turned.
            exif = b"Exif\0\0" + name + struct.pack(order + "HIH", 42, 8, 2)
            exif += struct.pack(order + "HHII", 0x100, 4, 1, 64) + struct.pack(order + "HHIHHI", 0x112, 3, 1, turn, 0, 0)
            jpeg(f"turned-{turn}-{name.decode()}", saved(picture((50, 37), 9), "JPEG", exif=exif))
    parts = picture((67, 45), 10).convert("YCbCr").split()
    shapes = {"440": [(1, 2), (1, 1), (1, 1)], "411": [(4, 1), (1, 1), (1, 1)], "410": [(4, 2), (1, 1), (1, 1)], "mixed": [(2, 2), (2, 1), (1, 1)],
              "small": [(1, 1), (2, 2), (2, 2)], "equal": [(2, 1), (2, 1), (2, 1)], "tall": [(1, 4), (1, 1), (1, 2)], "wide": [(2, 1), (1, 1), (2, 1)]}
    for name, shape in shapes.items():
        for apart in (False, True):
            jpeg(f"shape-{name}-{apart}", pack_jpeg((67, 45), parts, shape, apart, name == "440", 5 if name == "411" else 0, padding=apart))
    jpeg("shape-gray", pack_jpeg((67, 45), parts[:1], [(2, 2)], restart=4))
    jpeg("names", pack_jpeg((67, 45), picture((67, 45), 11).split(), [(1, 1)] * 3, ids=b"RGB"))
    print_parts = [ImageChops.invert(it) for it in picture((67, 45), 12, "CMYK").split()]
    adobe = b"\xff\xee\x00\x0eAdobe\x00\x64\x00\x00\x00\x00"
    jpeg("shape-print", pack_jpeg((67, 45), print_parts, [(2, 2), (1, 1), (1, 1), (2, 2)], marker=adobe + b"\x02"))

# ---- GIF, PNG that moves ----

def moving(name, data, mean=0, most=0, loops=None):
    image = opened(data); frames = []
    for index in range(image.n_frames):
        image.seek(index); shown = image.convert("RGBA").copy(); frames.append((round(image.info.get("duration", 0)), shown))
    want(name, data, frames, ANY if loops is None else loops, mean, most)

def pack_gif(size, colors, frames, loops=None, screen=None):
    """Each frame is (x, y, wide, tall, places in the colours, time, what comes after, clear place, interlaced, own colours)."""
    table = lambda own: b"".join(bytes(it) for it in own) + bytes(3 * (16 - len(own)))
    out = b"GIF89a" + struct.pack("<HHBBB", *(screen or size), 0x93, 0, 0) + table(colors)
    if loops is not None: out += b"!\xff\x0bNETSCAPE2.0\x03\x01" + struct.pack("<H", loops) + b"\0"
    for x, y, wide, tall, places, time, after, clear, laced, own in frames:
        out += b"!\xf9\x04" + struct.pack("<BHB", after << 2 | (clear is not None), time, clear or 0) + b"\0"
        out += b"," + struct.pack("<HHHHB", x, y, wide, tall, (0x83 if own else 0) | (0x40 if laced else 0)) + (table(own) if own else b"") + b"\x04"
        rows = [places[i * wide:(i + 1) * wide] for i in range(tall)]
        if laced: rows = [rows[i] for start, step in ((0, 8), (4, 8), (2, 4), (1, 2)) for i in range(start, tall, step)]
        # Codes stay at 5 bits if the table is cleared often enough.
        codes = [16]
        for index, place in enumerate(p for row in rows for p in row):
            if index and index % 14 == 0: codes.append(16)
            codes.append(place)
        bits = sum(code << (5 * i) for i, code in enumerate(codes + [17]))
        packed = bits.to_bytes((5 * (len(codes) + 1) + 7) // 8, "little")
        while packed: out += bytes([min(255, len(packed))]) + packed[:255]; packed = packed[255:]
        out += b"\0"
    return out + b";"

def gifs():
    for index, size in enumerate(SIZES + [(300, 200)]):
        for colors in (2, 5, 256):
            image = picture(size, index).quantize(colors)
            data = saved(image, "GIF", interlace=index % 2)
            want(f"plain-{size[0]}-{colors}.gif", data, [(0, opened(data))])
    # Noise fills the table of codes, and one colour makes the longest runs.
    noise = Image.frombytes("P", (200, 150), random.Random(1).randbytes(30000)); noise.putpalette(random.Random(2).randbytes(768))
    data = saved(noise, "GIF", interlace=0); want("noise.gif", data, [(0, opened(data))])
    data = saved(Image.new("P", (1000, 700), 3), "GIF"); want("one-color.gif", data, [(0, opened(data))])
    frames = [picture((80, 60), i).quantize(60) for i in range(6)]
    for after in (0, 1):
        options = dict(save_all=True, append_images=frames[1:], duration=[20, 40, 60, 80, 100, 120], loop=after * 3, disposal=after)
        moving(f"moving-{after}.gif", saved(frames[0], "GIF", **options), loops=[0, 4][after])
    # Everything that a frame can do, with the result made here from the same description.
    rand = random.Random(3); size = (23, 19)
    colors = [tuple(rand.randrange(256) for _ in range(3)) for _ in range(16)]
    for trial in range(12):
        canvas = [(0, 0, 0, 0)] * (size[0] * size[1]); list_of, result = [], []
        for number in range(8):
            x, y = (rand.randrange(size[0]), rand.randrange(size[1])) if number else (0, 0)
            wide, tall = (rand.randrange(1, size[0] - x + 1), rand.randrange(1, size[1] - y + 1)) if number else size
            places = [rand.randrange(16) for _ in range(wide * tall)]
            after, clear, laced = rand.randrange(4), rand.choice((None, rand.randrange(16))), rand.random() < 0.5
            own = [tuple(rand.randrange(256) for _ in range(3)) for _ in range(16)] if rand.random() < 0.3 else None
            before = canvas[:]
            for index, place in enumerate(places):
                if place != clear: canvas[(y + index // wide) * size[0] + x + index % wide] = (*(own or colors)[place], 255)
            image = Image.new("RGBA", size); image.putdata(canvas)
            time = rand.randrange(2, 50); result.append((time * 10, image)); list_of.append((x, y, wide, tall, places, time, after, clear, laced, own))
            if after == 2:
                for row in range(y, y + tall):
                    for column in range(x, x + wide): canvas[row * size[0] + column] = (0, 0, 0, 0)
            if after == 3: canvas = before
        want(f"turns-{trial}.gif", pack_gif(size, colors, list_of, trial % 3 if trial % 4 else None), result, [0, 2, 3][trial % 3] if trial % 4 else 1)
    places = [rand.randrange(16) for _ in range(23 * 19)]
    image = Image.new("RGB", size); image.putdata([colors[p] for p in places])
    want("no-size.gif", pack_gif(size, colors, [(0, 0, *size, places, 0, 0, None, False, None)], screen=(0, 0)), [(0, image)])

def pngs():
    frames = [picture((80, 60), i, "RGBA") for i in range(5)]
    for after in (0, 1, 2):
        times = [20, 50, 100, 500, 2000]
        options = dict(save_all=True, append_images=frames[1:], duration=times, disposal=after, loop=after)
        moving(f"moving-{after}-0.apng", saved(frames[0], "PNG", **options, blend=0), loops=after)
        # Pillow doesn't blend as the format says, so this is done here.
        result, canvas = [], Image.new("RGBA", (80, 60))
        for time, it in zip(times, frames):
            both = Image.alpha_composite(canvas, it); result.append((time, both)); canvas = both if after == 0 else canvas
        want(f"moving-{after}-1.apng", saved(frames[0], "PNG", **options, blend=1), result, after, 60, 3)
    # Small changes, so that only a part of each frame is stored.
    base, frames = picture((90, 70), 1), []
    for i in range(6):
        it = base.copy(); ImageDraw.Draw(it).rectangle((i * 9, i * 5, i * 9 + 20, i * 5 + 11), fill=(i * 40, 0, 255)); frames.append(it)
    moving("parts.apng", saved(frames[0], "PNG", save_all=True, append_images=frames[1:], duration=70), loops=0)
    moving("palette.apng", saved(frames[0].quantize(50), "PNG", save_all=True, append_images=[it.quantize(50) for it in frames[1:]], duration=70), loops=0)
    data = saved(frames[0], "PNG"); want("plain.png", data, [(0, opened(data))])

# ---- WebP ----

def webp(name, data, mean=0, most=0):
    want(f"{name}.webp", data, [(0, opened(data))], 1, mean, most)

class Config(ctypes.Structure):
    _fields_ = [(n, ctypes.c_float if n in ("quality", "target_psnr") else ctypes.c_int) for n in
        ("lossless quality method hint target_size target_psnr segments sns_strength filter_strength filter_sharpness filter_type "
         "autofilter alpha_compression alpha_filtering alpha_quality passes show_compressed preprocessing partitions "
         "partition_limit emulate_jpeg thread_level low_memory near_lossless exact delta_palette sharp_yuv qmin qmax").split()]

class Picture(ctypes.Structure):
    _fields_ = [("use_argb", ctypes.c_int), ("colorspace", ctypes.c_int), ("width", ctypes.c_int), ("height", ctypes.c_int),
        ("yuv", ctypes.c_void_p * 3), ("strides", ctypes.c_int * 2), ("a", ctypes.c_void_p), ("a_stride", ctypes.c_int), ("pad1", ctypes.c_uint32 * 2),
        ("argb", ctypes.c_void_p), ("argb_stride", ctypes.c_int), ("pad2", ctypes.c_uint32 * 3), ("writer", ctypes.c_void_p), ("custom", ctypes.c_void_p),
        ("extra_type", ctypes.c_int), ("extra", ctypes.c_void_p), ("stats", ctypes.c_void_p), ("error", ctypes.c_int), ("hook", ctypes.c_void_p),
        ("user", ctypes.c_void_p), ("rest", ctypes.c_uint8 * 256)]

def webp_with(image, **options):
    """Uses the library directly, since Pillow can't set most of what it can do."""
    library = ctypes.CDLL("libwebp.so.7")
    config, picture = Config(), Picture()
    assert library.WebPConfigInitInternal(ctypes.byref(config), 0, ctypes.c_float(options.pop("quality", 60)), 0x0210)
    for name, value in options.items(): setattr(config, name, value)
    assert library.WebPValidateConfig(ctypes.byref(config))
    assert library.WebPPictureInitInternal(ctypes.byref(picture), 0x0210)
    picture.width, picture.height, picture.use_argb = *image.size, 1
    data = image.convert("RGBA").tobytes()
    assert library.WebPPictureImportRGBA(ctypes.byref(picture), data, image.width * 4)
    out = bytearray()
    kind = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(ctypes.c_uint8), ctypes.c_size_t, ctypes.c_void_p)
    writer = kind(lambda bytes_, size, _: out.extend(ctypes.string_at(bytes_, size)) or 1)
    picture.writer = ctypes.cast(writer, ctypes.c_void_p)
    assert library.WebPEncode(ctypes.byref(config), ctypes.byref(picture)), picture.error
    library.WebPPictureFree(ctypes.byref(picture))
    return bytes(out)

def webps():
    for index, size in enumerate(SIZES + [(300, 200)]):
        at = f"{size[0]}x{size[1]}"
        for mode in ("RGB", "RGBA"):
            image = picture(size, index, mode)
            for method in (0, 3, 6): webp(f"exact-{at}-{mode}-{method}", saved(image, "WEBP", lossless=True, method=method, quality=method * 16, exact=True))
            for quality in (5, 50, 95): webp(f"lossy-{at}-{mode}-{quality}", saved(image, "WEBP", quality=quality, method=index % 7), 60, 3)
        for colors in (1, 2, 3, 4, 9, 16, 17, 200): webp(f"colors-{at}-{colors}", saved(picture(size, index).quantize(colors).convert("RGB"), "WEBP", lossless=True, method=4))
    noise = Image.frombytes("RGBA", (90, 70), random.Random(1).randbytes(90 * 70 * 4))
    webp("noise-exact", saved(noise, "WEBP", lossless=True, exact=True)); webp("noise-lossy", saved(noise, "WEBP", quality=80), 60, 3)
    for quality in (0, 30, 100): webp(f"alpha-{quality}", saved(picture((120, 90), 4, "RGBA"), "WEBP", quality=70, alpha_quality=quality), 60, 3)
    try: ctypes.CDLL("libwebp.so.7")
    except OSError: print("Without libwebp.so.7 some kinds of WebP aren't tested.")
    else:
        image, clear = picture((150, 110), 5), picture((150, 110), 5, "RGBA")
        for kind in (0, 1):
            for sharp in (0, 3, 7):
                for strength in (10, 60, 100):
                    webp(f"smooth-{kind}-{sharp}-{strength}", webp_with(image, filter_type=kind, filter_sharpness=sharp, filter_strength=strength, quality=20, method=sharp % 5), 60, 3)
        for count in (1, 2, 3, 4): webp(f"kinds-{count}", webp_with(image, segments=count, sns_strength=100, partitions=count - 1, quality=40), 60, 3)
        for packing in (0, 1):
            for kind in (0, 1, 2): webp(f"alpha-{packing}-{kind}", webp_with(clear, alpha_compression=packing, alpha_filtering=kind), 60, 3)
        webp("near-exact", webp_with(clear, lossless=1, near_lossless=40, exact=1))
    # The library blends without premultiplying, so its results are a little different.
    for clear in (False, True):
        frames = [picture((80, 60), i, "RGBA" if clear else "RGB") for i in range(6)]
        for lossless in (False, True):
            options = dict(save_all=True, append_images=frames[1:], duration=[20, 40, 60, 80, 100, 120], loop=3, lossless=lossless, quality=60)
            moving(f"moving-{clear}-{lossless}.webp", saved(frames[0], "WEBP", **options), 100 if clear else 60 if not lossless else 0, 5 if clear else 0 if lossless else 3, loops=3)
    base, frames = picture((90, 70), 1), []
    for i in range(6):
        it = base.copy(); ImageDraw.Draw(it).rectangle((i * 9, i * 5, i * 9 + 20, i * 5 + 11), fill=(i * 40, 0, 255)); frames.append(it)
    moving("parts.webp", saved(frames[0], "WEBP", save_all=True, append_images=frames[1:], duration=70, lossless=True), loops=0)

# ---- BMP and icons ----

def pack_bmp(size, depth, rows, colors=b"", packing=0, header=40, masks=b"", down=False, count=0, gap=0):
    wide, tall = size
    if header == 12: head = struct.pack("<IHHHH", 12, wide, tall, 1, depth)
    else:
        head = struct.pack("<IiiHHIIiiII", header, wide, -tall if down else tall, 1, depth, packing, len(rows), 0, 0, count, 0)
        head += masks + bytes(max(0, header - 40 - len(masks)))
    start = 14 + len(head) + len(colors) + gap
    return b"BM" + struct.pack("<IHHI", start + len(rows), 0, 0, start) + head + colors + bytes(gap) + rows

def bmps():
    for index, size in enumerate([(1, 1), (7, 5), (8, 8), (33, 31), (90, 70)]):
        at = f"{size[0]}x{size[1]}"
        for mode in ("1", "L", "P", "RGB", "RGBA"):
            image = picture(size, index, "RGBA" if mode == "RGBA" else "RGB")
            image = image.quantize(40) if mode == "P" else image.convert(mode)
            data = saved(image, "BMP"); want(f"plain-{at}-{mode}.bmp", data, [(0, opened(data))])
        wide, tall = size; image = picture(size, index)
        pad = lambda row, down: row + bytes(-len(row) % 4)
        for colors in (2, 16, 200):
            small = image.quantize(colors); places = list(small.getdata()); depth = {2: 1, 16: 4, 200: 8}[colors]
            palette = small.getpalette()[:colors * 3]; palette += [0] * (colors * 3 - len(palette))
            table = b"".join(bytes(palette[i * 3:i * 3 + 3][::-1]) + b"\0" for i in range(colors))
            def packed(row): return bytes(sum(v << (8 - depth - j * depth) for j, v in enumerate(row[i:i + 8 // depth])) for i in range(0, wide, 8 // depth))
            rows = [places[i * wide:(i + 1) * wide] for i in range(tall)]
            for down in (False, True):
                body = b"".join(pad(packed(row), 0) for row in (rows if down else rows[::-1]))
                want(f"places-{at}-{colors}-{down}.bmp", pack_bmp(size, depth, body, table, down=down, count=colors, gap=down * 6), [(0, small)])
            if colors != 200:
                old = b"".join(table[i:i + 3] for i in range(0, len(table), 4))
                want(f"old-{at}-{colors}.bmp", pack_bmp(size, depth, b"".join(pad(packed(row), 0) for row in rows[::-1]), old, header=12), [(0, small)])
            if colors == 2: continue
            # Runs, and pixels as they are, which there have to be three of.
            half = depth == 4; body = bytearray(); rand = random.Random(index)
            for number, row in enumerate(rows[::-1]):
                x = 0
                while x < wide:
                    run = 1
                    while x + run < wide and run < 255 and row[x + run] == row[x]: run += 1
                    if run > 2 or wide - x < 3 or rand.random() < 0.3: body += bytes([run, row[x] * 17 if half else row[x]]); x += run; continue
                    count = min(rand.randrange(3, 40), wide - x); part = row[x:x + count]; x += count
                    raw = bytes(a << 4 | b for a, b in zip(part[::2], part[1::2] + [0])) if half else bytes(part)
                    body += bytes([0, count]) + raw + bytes(len(raw) % 2)
                body += b"\0\0" if number + 1 < tall else b"\0\1"
            want(f"runs-{at}-{colors}.bmp", pack_bmp(size, depth, bytes(body), table, 2 if half else 1, count=colors), [(0, small)])
        pixels = list(image.getdata())
        for name, shape in {"555": (5, 5, 5), "565": (5, 6, 5)}.items():
            r, g, b = shape; body = b""
            result = Image.new("RGB", size); result.putdata([(p[0] >> 3, p[1] >> (8 - g), p[2] >> 3) for p in pixels])
            values = [(p[0] >> 3) << (g + b) | (p[1] >> (8 - g)) << b | p[2] >> 3 for p in pixels]
            result.putdata([tuple((v >> (8 - n)) * 255 // ((1 << n) - 1) for v, n in zip(p, shape)) for p in pixels])
            for row in range(tall - 1, -1, -1): body += pad(struct.pack(f"<{wide}H", *values[row * wide:(row + 1) * wide]), 0)
            masks = struct.pack("<III", ((1 << r) - 1) << (g + b), ((1 << g) - 1) << b, (1 << b) - 1)
            want(f"bits-{at}-{name}.bmp", pack_bmp(size, 16, body, masks=masks, packing=3), [(0, result)])
            if name == "555": want(f"bits-{at}-plain.bmp", pack_bmp(size, 16, body), [(0, result)])
        if index == 0: continue
        clear = picture(size, index, "RGBA"); masks = struct.pack("<IIII", 0xff0000, 0xff00, 0xff, 0xff000000)
        want(f"alpha-{at}.bmp", pack_bmp(size, 32, clear.transpose(Image.FLIP_TOP_BOTTOM).tobytes("raw", "BGRA"), header=124, masks=masks, packing=3), [(0, clear)])
        none = clear.copy(); none.putalpha(0)
        want(f"no-alpha-{at}.bmp", pack_bmp(size, 32, none.transpose(Image.FLIP_TOP_BOTTOM).tobytes("raw", "BGRA"), header=108, masks=masks, packing=3), [(0, clear.convert("RGB"))])
    skipped = [[1, 1, 0, 0, 0], [0, 0, 0, 2, 2], [0, 0, 0, 0, 0], [3, 0, 0, 0, 0]]
    colors = [(9, 8, 7), (255, 0, 0), (0, 255, 0), (0, 0, 255)]
    image = Image.new("RGB", (5, 4)); image.putdata([colors[p] for row in skipped for p in row])
    table = b"".join(bytes(c[::-1]) + b"\0" for c in colors)
    want("skipped.bmp", pack_bmp((5, 4), 8, bytes([1, 3, 0, 2, 2, 2, 2, 2, 0, 0, 2, 1, 0, 1]), table, 1, count=4), [(0, image)])
    icon = picture((256, 256), 3, "RGBA")
    for kind in ("png", "bmp"):
        for sizes in ([(16, 16)], [(16, 16), (48, 48), (32, 32)], [(64, 64), (256, 256)]):
            data = saved(icon, "ICO", sizes=sizes, bitmap_format=kind); it = opened(data); it.size = max(sizes); it.load()
            want(f"icon-{kind}-{len(sizes)}-{max(sizes)[0]}.ico", data, [(0, it)])
    # Without alpha a mask says what is clear.
    size = (16, 16); image = picture(size, 5); mask = [(x * y) % 3 == 0 for y in range(16) for x in range(16)]
    body = image.transpose(Image.FLIP_TOP_BOTTOM).tobytes("raw", "BGR")
    bits = b"".join(sum(mask[y * 16 + x] << (15 - x) for x in range(16)).to_bytes(2, "big") + b"\0\0" for y in range(15, -1, -1))
    inner = struct.pack("<IiiHHIIiiII", 40, 16, 32, 1, 24, 0, 0, 0, 0, 0, 0) + body + bits
    result = image.convert("RGBA"); result.putdata([(0, 0, 0, 0) if m else p for p, m in zip(result.getdata(), mask)])
    for kind in (1, 2): want(f"mask-{kind}.ico", struct.pack("<HHHBBBBHHII", 0, kind, 1, 16, 16, 0, 0, 1, 24, len(inner), 22) + inner, [(0, result)])

# ---- Sixel ----

def sixels():
    for index, size in enumerate([(1, 1), (7, 5), (33, 31), (120, 90)]):
        for colors in (2, 60, 255):
            for clear in (False, True):
                small = picture(size, index).quantize(colors); places = small.load(); palette = small.getpalette()
                shares = [[round(v / 2.55) for v in palette[i * 3:i * 3 + 3]] for i in range(len(palette) // 3)]
                out = f'0;{1 if clear else 0};q"1;1;{size[0]};{size[1]}' + "".join(f"#{i};2;{';'.join(map(str, s))}" for i, s in enumerate(shares))
                left = {0} if clear else set()
                for top in range(0, size[1], 6):
                    for color in sorted({places[x, y] for x in range(size[0]) for y in range(top, min(top + 6, size[1]))} - left):
                        letters = [chr(63 + sum((places[x, y] == color) << (y - top) for y in range(top, min(top + 6, size[1])))) for x in range(size[0])]
                        out += f"#{color}"; run = 1
                        for i, letter in enumerate(letters):
                            if i + 1 < len(letters) and letters[i + 1] == letter: run += 1; continue
                            out += f"!{run}{letter}" if run > 3 else letter * run; run = 1
                        out += "$\n"
                    out += "-"
                image = Image.new("RGBA", size)
                image.putdata([(0, 0, 0, 0) if p in left else (*((v * 255 + 50) // 100 for v in shares[p]), 255) for p in small.getdata()])
                want(f"{size[0]}x{size[1]}-{colors}-{clear}.six", out.encode(), [(0, image)])

def large(path):
    noise = Image.effect_noise((1000, 750), 60).resize((4000, 3000), Image.BICUBIC)
    image = picture((4000, 3000), 1)
    image = ImageChops.add(image, Image.merge("RGB", [noise] * 3), 1.0, -128).filter(ImageFilter.GaussianBlur(1))
    image.save(path, "JPEG", quality=88)
    image.save(path + ".progressive", "JPEG", quality=88, progressive=True)

if __name__ == "__main__":
    with ProcessPoolExecutor() as pool:
        jobs = [pool.submit(it) for it in (jpegs, gifs, pngs, webps, bmps, sixels)] + ([pool.submit(large, sys.argv[2])] if len(sys.argv) > 2 else [])
        for job in jobs: job.result()
