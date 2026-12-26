#!/usr/bin/env python3
"""Writes src/bidi.rt: what Unicode says of a letter's direction, its mirror image, how it joins, and what makes one sign
of several. Python doesn't have this built in, so the files come from unicode.org. A folder that is given keeps them:
tools/bidi.py [folder] > src/bidi.rt"""
import os, re, sys, tempfile, unicodedata, urllib.request

VERSION = "17.0.0"
FILES = {
    "bidi": "extracted/DerivedBidiClass.txt", "brackets": "BidiBrackets.txt", "mirrors": "BidiMirroring.txt",
    "joining": "extracted/DerivedJoiningType.txt", "emoji": "emoji/emoji-data.txt", "breaks": "auxiliary/GraphemeBreakProperty.txt",
    "core": "DerivedCoreProperties.txt",
}
CLASSES = ["L", "R", "AL", "EN", "ES", "ET", "AN", "CS", "NSM", "BN", "B", "S", "WS", "ON",
           "LRE", "LRO", "RLE", "RLO", "PDF", "LRI", "RLI", "FSI", "PDI"]
LONG = {"Left_To_Right": "L", "Right_To_Left": "R", "Arabic_Letter": "AL", "European_Terminator": "ET", "Boundary_Neutral": "BN"}

folder = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp()
os.makedirs(folder, exist_ok=True)

def lines(which):
    """The fields of each line, and whether it says what letters are that no other line has."""
    file = os.path.join(folder, os.path.basename(FILES[which]))
    if not os.path.exists(file):
        urllib.request.urlretrieve(f"https://www.unicode.org/Public/{VERSION}/ucd/{FILES[which]}", file)
    with open(file, encoding="utf-8") as text:
        head = text.readline()
        assert VERSION in head or which == "emoji", f"{file} isn't of Unicode {VERSION}"
        for line in text:
            rest = re.match(r"# @missing: (.*)", line)
            line = rest.group(1) if rest else line.split("#")[0]
            if line.strip():
                yield [it.strip() for it in line.split(";")], bool(rest)

def codes(field):
    ends = [int(it, 16) for it in field.split("..")]
    return range(ends[0], ends[-1] + 1)

def ranges(of):
    """Joins neighbours with the same value: (first, last, value)."""
    found = []
    for code in sorted(of):
        if found and found[-1][1] == code - 1 and found[-1][2] == of[code]: found[-1][1] = code
        else: found.append([code, code, of[code]])
    return found

def table(name, about, kind, words):
    out, line = [f"/// {about}", f"pub const {name}: [{kind}; {len(words)}] = ["], "   "
    for word in words:
        if len(line) + len(word) + 2 > 118: out.append(line); line = "   "
        line += f" {word},"
    print("\n".join(out + [line, "];\n"]))

def valued(name, about, of):
    table(name, about, "(u32, u32, u8)", [f"(0x{a:x}, 0x{b:x}, {value})" for a, b, value in ranges(of)])

def plain(name, about, of):
    table(name, about, "(u32, u32)", [f"(0x{a:x}, 0x{b:x})" for a, b, _ in ranges(dict.fromkeys(of, 0))])

print(f"// Written by tools/bidi.py, from Unicode {VERSION}.\n")

bidi = {}
known = list(lines("bidi"))
for only_missing in (True, False):
    for (field, value), is_missing in known:
        if is_missing == only_missing:
            bidi.update(dict.fromkeys(codes(field), LONG.get(value, value)))
print("// Classes of the bidirectional algorithm, in the order of its table 4.")
print("\n".join(f"pub const {name}: u8 = {number};" for number, name in enumerate(CLASSES)) + "\n")
valued("DIRECTIONS", "The class of each letter. Those that aren't here are L.", {code: value for code, value in bidi.items() if value != "L"})

pairs = [(int(a, 16), int(b, 16), kind) for (a, b, kind), _ in lines("brackets") if kind in "oc"]
table("BRACKETS", "A bracket, the one that belongs to it, and whether it opens.", "(u32, u32, bool)",
      [f"(0x{a:x}, 0x{b:x}, {'true' if kind == 'o' else 'false'})" for a, b, kind in sorted(pairs)])
mirrors = [(int(it[0], 16), int(it[1], 16)) for it, is_missing in lines("mirrors") if not is_missing]
table("MIRRORS", "What a letter looks like from the other side.", "(u32, u32)", [f"(0x{a:x}, 0x{b:x})" for a, b in sorted(mirrors)])

# Bit 1 is to the letter before, and bit 2 to the one after. Marks are seen through, and aren't here since they have no cell.
JOINING = {"R": 1, "L": 2, "D": 3, "C": 3}
valued("JOINING", "Which neighbours a letter joins: 1 is the one before, 2 the one after, and 3 both.",
       {code: JOINING[it[1]] for it, is_missing in lines("joining") if it[1] in JOINING for code in codes(it[0])})

emoji = {}
for it, is_missing in lines("emoji"):
    if not is_missing: emoji.setdefault(it[1], set()).update(codes(it[0]))
plain("PICTURES", "Letters that can be joined to others: Extended_Pictographic.", emoji["Extended_Pictographic"])
plain("SIGNS_OF_EMOJI", "Letters that can be emoji: Emoji.", emoji["Emoji"])
plain("TINTED", "Emoji that a skin tone can follow: Emoji_Modifier_Base.", emoji["Emoji_Modifier_Base"])

print("// What is before and after a letter in a sign that is made of several: Grapheme_Cluster_Break.")
BREAKS = ["CONTROL", "EXTEND", "SPACING", "PREPEND", "HANGUL_L", "HANGUL_V", "HANGUL_T", "HANGUL_LV", "HANGUL_LVT", "ZWJ", "REGIONAL"]
NAMES = dict(zip(["Control", "Extend", "SpacingMark", "Prepend", "L", "V", "T", "LV", "LVT", "ZWJ", "Regional_Indicator"], BREAKS))
print("pub const OTHER: u8 = 0;\n" + "\n".join(f"pub const {name}: u8 = {number + 1};" for number, name in enumerate(BREAKS)) + "\n")
NAMES.update(CR="CONTROL", LF="CONTROL")
breaks = {code: NAMES[it[1]] for it, is_missing in lines("breaks") if not is_missing for code in codes(it[0])}
# Each whole syllable of Hangul is known from its number.
valued("BREAKS", "Those of all letters but whole Hangul syllables.", {code: value for code, value in breaks.items() if not 0xAC00 <= code <= 0xD7A3})
conjunct = {}
for it, is_missing in lines("core"):
    if not is_missing and it[1] == "InCB": conjunct.setdefault(it[2], set()).update(codes(it[0]))
plain("CONSONANTS", "Consonants of scripts in which several can make one sign: InCB=Consonant.", conjunct["Consonant"])
plain("LINKERS", "What links them: InCB=Linker.", conjunct["Linker"])

# This Python does have, except for Korean, which goes by the numbers of its letters.
composed = []
for code in range(0x110000):
    parts = unicodedata.normalize("NFD", chr(code)) if not 0xAC00 <= code <= 0xD7A3 else ""
    pair = unicodedata.decomposition(chr(code)).split() if parts != chr(code) and parts else []
    if len(pair) == 2 and unicodedata.normalize("NFC", chr(code)) == chr(code) and not pair[0].startswith("<"):
        composed.append((int(pair[0], 16), int(pair[1], 16), code))
table("COMPOSED", "A letter, an accent, and the letter that has it. Korean ones aren't here.", "(u32, u32, u32)",
      [f"(0x{a:x}, 0x{b:x}, 0x{c:x})" for a, b, c in sorted(composed)])
