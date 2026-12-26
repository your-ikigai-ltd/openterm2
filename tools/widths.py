#!/usr/bin/env python3
"""Writes src/widths.rt: which letters take no cell, and which take two. Python has Unicode's data built in."""
import sys, unicodedata

def ranges(test):
    found, start = [], None
    for code in range(0x300, 0x110001):
        hit = code < 0x110000 and test(code)
        if hit and start is None: start = code
        if not hit and start is not None: found.append((start, code - 1)); start = None
    return found

def no_cell(code):
    kind = unicodedata.category(chr(code))
    return kind in ("Mn", "Me") or (kind == "Cf" and code != 0x00AD and not 0x600 <= code <= 0x605) or 0x1160 <= code <= 0x11FF

def two_cells(code):
    return unicodedata.east_asian_width(chr(code)) in "WF" and not no_cell(code)

def table(name, about, found):
    out, line = [f"/// {about}", f"const {name}: [(u32, u32); {len(found)}] = ["], "   "
    for a, b in found:
        word = f" (0x{a:x}, 0x{b:x}),"
        if len(line) + len(word) > 118: out.append(line); line = "   "
        line += word
    return "\n".join(out + [line, "];"])

print(f"// Written by tools/widths.py, from Unicode {unicodedata.unidata_version}.\n")
print(table("NARROWEST", "Letters that take no cell of their own.", ranges(no_cell)) + "\n")
print(table("WIDEST", "Letters that take two cells.", ranges(two_cells)))
