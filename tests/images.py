#!/usr/bin/env python3
"""Writes PNG images of many kinds, and beside each the pixels that it should have: tests/images.py FOLDER"""
import random, struct, sys, zlib
random.seed(7)
folder = sys.argv[1]

def chunk(kind, body): return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

def paeth(a, b, c):
    p = a + b - c
    da, db, dc = abs(p - a), abs(p - b), abs(p - c)
    return a if da <= db and da <= dc else b if db <= dc else c

def pack(samples, depth):
    if depth == 16: return b"".join(struct.pack(">H", s * 257) for s in samples)
    if depth == 8: return bytes(samples)
    out, bits, count = bytearray(), 0, 0
    for s in samples:
        bits = bits << depth | s; count += depth
        if count == 8: out.append(bits); bits = count = 0
    if count: out.append(bits << (8 - count))
    return bytes(out)

def lines(rows, depth, channels):
    step, out, before = max(1, channels * depth // 8), b"", None
    for row in rows:
        raw = pack(row, depth); kind = random.randrange(5); line = bytearray()
        for i, value in enumerate(raw):
            a = raw[i - step] if i >= step else 0
            b = before[i] if before else 0
            c = before[i - step] if before and i >= step else 0
            line.append((value - [0, a, b, (a + b) // 2, paeth(a, b, c)][kind]) & 255)
        out += bytes([kind]) + bytes(line); before = raw
    return out

def write(name, kind, depth, laced=False, level=9, strategy=0, size=(37, 23)):
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[kind]
    top = 256 if depth >= 8 else 1 << depth
    wide, tall = size
    palette = [(random.randrange(256), random.randrange(256), random.randrange(256)) for _ in range(top)] if kind == 3 else []
    alphas = [random.randrange(256) for _ in range(top // 2)] if kind == 3 else []
    image = [[[(x * 7 + y * 3 + c * 50 + (random.randrange(9) if level else 0)) % top for c in range(channels)] for x in range(wide)] for y in range(tall)]
    passes = [(0, 0, 8, 8), (4, 0, 8, 8), (0, 4, 4, 8), (2, 0, 4, 4), (0, 2, 2, 4), (1, 0, 2, 2), (0, 1, 1, 2)] if laced else [(0, 0, 1, 1)]
    raw = b""
    for x0, y0, dx, dy in passes:
        rows = [[s for x in range(x0, wide, dx) for s in image[y][x]] for y in range(y0, tall, dy)]
        if rows and rows[0]: raw += lines(rows, depth, channels)
    packer = zlib.compressobj(level, zlib.DEFLATED, 15, 9, strategy)
    data = packer.compress(raw) + packer.flush()
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", wide, tall, depth, kind, 0, 0, laced))
    if palette: png += chunk(b"PLTE", b"".join(map(bytes, palette))) + chunk(b"tRNS", bytes(alphas))
    half = len(data) // 2
    png += chunk(b"IDAT", data[:half]) + chunk(b"IDAT", data[half:]) + chunk(b"IEND", b"")
    out = b""
    for row in image:
        for s in row:
            if kind == 3: (r, g, b), a = palette[s[0]], alphas[s[0]] if s[0] < len(alphas) else 255
            elif kind in (0, 4): r = g = b = s[0] * 255 // (top - 1); a = s[1] if kind == 4 else 255
            else: r, g, b = s[:3]; a = s[3] if kind == 6 else 255
            p = lambda v: (v * a + 127) // 255
            out += struct.pack("<I", a << 24 | p(r) << 16 | p(g) << 8 | p(b))
    open(f"{folder}/{name}.png", "wb").write(png); open(f"{folder}/{name}.argb", "wb").write(out)

for kind, depths in {0: (1, 2, 4, 8, 16), 2: (8, 16), 3: (1, 2, 4, 8), 4: (8, 16), 6: (8, 16)}.items():
    for depth in depths:
        write(f"{kind}-{depth}", kind, depth); write(f"{kind}-{depth}-laced", kind, depth, True)
write("stored", 6, 8, level=0); write("fixed", 6, 8, strategy=zlib.Z_FIXED); write("tiny", 2, 8, True, size=(1, 1))
write("large", 6, 8, size=(400, 300))
