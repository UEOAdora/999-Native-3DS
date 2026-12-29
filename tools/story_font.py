"""Resolve the local ACG bitmap indices to the same strike as system buttons."""
import re
import struct
from pathlib import Path

from PIL import ImageFont


def menu_face():
    return ImageFont.truetype("C:/Windows/Fonts/simsun.ttc", 16)


def read_codes():
    codes = {}
    for line in Path(__file__).with_name("story_codes.txt").read_text("utf8").splitlines():
        start, chars = line.split()
        for j, c in enumerate(chars, int(start)):
            if c != "?":
                if j in codes or c in codes.values():
                    raise ValueError(f"Duplicate character mapping at {j}")
                codes[j] = c
    return codes


def bitmap_codes(kan):
    codes = read_codes()
    lookup = {}
    # The localized font stores Han characters in a private order. Only the
    # punctuation, kana and full-width alphanumeric ranges still use CP932.
    for i in range(3274):
        pos = 16 + 30 * i
        key = int.from_bytes(kan[pos:pos + 2], "little")
        rows = struct.unpack_from("<11H", kan, pos + 8)
        c = codes.get(i)
        if 0x8140 <= key < 0x8400:
            c = key.to_bytes(2, "big").decode("cp932", errors="ignore")
        if any(rows) and c:
            if lookup.setdefault(rows, c) != c:
                lookup[rows] = None
    return lookup


def strike(face, c):
    mask, (left, top) = face.getmask2(c, mode="1")
    w, h = mask.size
    rows = [0] * 16
    for y in range(h):
        for x in range(w):
            if mask[y*w+x]:
                if not (0 <= x+left < 15 and 0 <= y+top < 16):
                    return None
                rows[y+top] |= 1 << (x+left)
    return rows if any(rows) else None


def fallback(glyph):
    # Keep private signs and unresolved glyphs, centred in the new cell.
    def repeat(ink):
        return {min((i, i-1, i+1), key=ink.__getitem__) for i in (2, 5, 8)}
    dx = repeat([sum(row >> i & 1 for row in glyph) for i in range(11)])
    dy = repeat([row.bit_count() for row in glyph])
    rows = [0]
    for j, row in enumerate(glyph):
        bits = [row >> i & 1 for i in range(11) for _ in range(1 + (i in dx))]
        rows.extend([sum(v << i for i, v in enumerate(bits))] * (1 + (j in dy)))
    return rows + [0]


def glyph_table(path, name):
    body = path.read_text("utf8").split("static const Glyph " + name + "[]={")[1].split("};")[0]
    values = list(map(int, re.findall(r"\d+", body)))
    if len(values) % 11:
        raise ValueError(name)
    return [tuple(values[i:i+11]) for i in range(0, len(values), 11)]


def build(local):
    from data import rom

    face = menu_face()
    lookup = bitmap_codes(rom.getFileByName("etc/kanji.dat"))
    result = []
    for src, name, dest in (("game.h", "glyphs", "storyFont"),
                            ("supplement.h", "dsCharacters", "roomFont")):
        result.append("static const unsigned short " + dest + "Song[][16]={")
        source = glyph_table(local / src, name)
        mapped = 0
        for glyph in source:
            char = lookup.get(glyph)
            rows = strike(face, char) if char else None
            mapped += bool(rows)
            result.append("{" + ",".join(map(str, rows or fallback(glyph))) + "},")
        result.append("};")
        result.append("static const unsigned short " + dest + "Dot[][16]={")
        for glyph in source:
            result.append("{" + ",".join(map(str, fallback(glyph))) + "},")
        result.append("};")
        print(f"{dest}: {mapped}/{len(source)} menu glyphs")
    # Keep the pinned menu atlas unchanged. Show both strikes side by side.
    result.append("static const unsigned short fontLabels[][16]={")
    by_char = {c: g for g, c in lookup.items()}
    for c in "正文字体宋体点阵淳平":
        result.append("{" + ",".join(map(str, strike(face, c))) + "},")
    for c in "淳平":
        result.append("{" + ",".join(map(str, fallback(by_char[c]))) + "},")
    result.append("};")
    (local / "story_font.h").write_text("\n".join(result)+"\n", encoding="ascii")
