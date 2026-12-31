"""Rebuild the investigation HUD from local DS OBJ captures and item tiles."""

import csv
import json
import struct

import numpy as np
import legacy_pack
from legacy_art import pack
from PIL import Image

from data import rom, root, script, story

local = root / "local"
cache = local / "roomHUD"
# OAM shape and size in tiles, indexed by attr0 and attr1.
SHAPES = (
    ((1, 1), (2, 2), (4, 4), (8, 8)),
    ((2, 1), (4, 1), (4, 2), (8, 4)),
    ((1, 2), (1, 4), (2, 4), (4, 8)),
)


def tiles(indices, w, h):
    return indices.reshape(h, w, 8, 8).transpose(0, 2, 1, 3).reshape(8 * h, 8 * w)


def sprites(step):
    buf = (cache / f"hud{step}.bin").read_bytes()
    assert len(buf) == 1024 + 16384 + 512
    palette = np.frombuffer(buf, "<u2", 256, 17408)
    layer = np.zeros((192, 256), "<u2")
    for a, b, c, _ in struct.iter_unpack("<4H", buf[:1024]):
        x, y = b & 511, a & 255
        if x >= 256 or y >= 192 or not a & 0x2000:
            continue
        # These reference frames use untransformed 8-bit sub-screen objects.
        assert not (a & 0x300 or b & 0x3000 or c & 0xFC00)
        w, h = SHAPES[a >> 14][b >> 14]
        raw = np.frombuffer(buf, "u1", 64 * w * h, 1024 + 128 * c)
        dst = layer[y:y + 8 * h, x:x + 8 * w]
        idx = tiles(raw, w, h)[:dst.shape[0], :dst.shape[1]]
        dst[idx != 0] = palette[idx[idx != 0]] | 0x8000
    return layer


def item(name):
    name = name[1:].replace("予備", "β備").encode("cp932").decode("latin1")
    raw = rom.getFileByName("item/" + name + ".dat")
    assert raw[:4] == b"SIR0" and len(raw) == 592
    px, pal = struct.unpack_from("<II", raw, 0x230)
    packed = np.frombuffer(raw, "u1", 512, px)
    idx = tiles(np.stack((packed & 15, packed >> 4), -1), 4, 4)
    assert not idx[24:].any() and not idx[:, 24:].any()
    colors = np.frombuffer(raw, "<u2", 16, pal)
    return np.where(idx, colors[idx] | 0x8000, 0)[:24, :24]


def verify(step, layer):
    # Compare opaque texels against the actual lower screen before scaling.
    with Image.open(cache / f"s{step}.png") as im:
        pixels = np.asarray(im, dtype=np.uint16)[192:] >> 3
    rgb = pixels[..., 0] | (pixels[..., 1] << 5) | (pixels[..., 2] << 10)
    assert np.all((layer == 0) | ((layer & 0x7fff) == rgb)), step


def scale(layer, key, source, rows, unique=None):
    # Premultiplied resampling prevents black fringes at transparent edges.
    rgb = np.stack([((layer >> s) & 31) for s in (0, 5, 10)], axis=-1)
    rgba = np.empty((*layer.shape, 4), "u1")
    rgba[..., :3] = (rgb << 3) | (rgb >> 2)
    rgba[..., 3] = (layer != 0) * 255
    h, w = layer.shape
    raw = Image.fromarray(rgba)
    sharp = Image.fromarray(scale3x(rgba))
    if not legacy_pack.hd:
        large, method = sharp, "Scale3x"
    elif unique is None:
        from icon_layers import hud
        large, method = hud(key,raw), "ImageGen · 按钮"
    else:
        from icon_layers import icon
        large, method = icon(int(key[5:]),source.split(" / ")[1],unique,sharp)
    name = key + ".png"
    raw.save(local / "legacy" / "hud" / "source" / name)
    large.save(local / "legacy" / "hud" / "3x" / name)
    rows.append((name, source, w, h, *large.size, method))
    r, g, b, a = (np.asarray(large, dtype=np.uint16) >> 4).transpose(2, 0, 1)
    return ((r << 12) | (g << 8) | (b << 4) | a).astype("<u2")


def lower(path):
    with Image.open(path) as im:
        return np.array(im, dtype=np.uint16)[192:]


def scale3x(rgb):
    # Scale3x joins diagonals only where adjoining original colours agree.
    # Blend in a Lanczos reconstruction for the brushed metal and paper grain.
    h, w = rgb.shape[:2]
    shifts = np.arange(rgb.shape[-1]-1, -1, -1, dtype=np.uint32) * 8
    p = np.pad(rgb.astype(np.uint32) @ (1 << shifts), 1, mode="edge")
    a, b, c, d, e, f, g, k, i = (
        p[y:y+h, x:x+w] for y in range(3) for x in range(3)
    )
    mask = (b != k) & (d != f)
    out = np.stack([
        np.where(mask & cond, val, e) for cond, val in (
            (d == b, d), (((d == b) & (e != c)) | ((b == f) & (e != a)), b),
            (b == f, f), (((d == b) & (e != g)) | ((d == k) & (e != a)), d),
            (False, e), (((b == f) & (e != i)) | ((k == f) & (e != c)), f),
            (d == k, d), (((d == k) & (e != i)) | ((k == f) & (e != g)), k),
            (k == f, f),
        )
    ]).reshape(3, 3, h, w).transpose(2, 0, 3, 1).reshape(h*3, w*3)
    return ((out[..., None] >> shifts) & 255).astype("u1")


def enlarge(rgb):
    h, w = rgb.shape[:2]
    sharp = scale3x(rgb).astype(np.uint16)
    soft = Image.fromarray(rgb.astype("u1")).resize((w*3, h*3), Image.Resampling.LANCZOS)
    r, g, b = ((sharp + np.asarray(soft)) // 2).transpose(2, 0, 1)
    return (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype("<u2")


def tools_art(rows):
    from tiles import tiles as swizzle

    calc, files, last = (lower(cache / (n + ".png")) for n in ("calc", "files", "files2"))
    lcd = np.zeros((224, 256, 3), "u1")
    lcd[:192] = calc
    digits = []
    for digit in range(10):
        cell = lower(cache / f"lcd{digit}.png")[14:40, 223:242]
        assert (cell[..., 1] > 220).any(), digit
        digits.append((cell[..., 1] > 220).tobytes())
        lcd[194:220, digit*22:digit*22+19] = cell
    assert len(set(digits)) == 10, "Missed DS calculator input"
    # Extract named handbook tabs and a blank for story-dependent titles.
    directory = files.copy()
    directory[31:165, 20:242] = last[143:165, 20:242][np.arange(134) % 22]
    directory[173:188, 110:144] = files[173:188, 70:104]
    originals = []
    for n in range(11):
        page = files if n < 6 else last
        y = (34, 55, 77, 99, 121, 143)[n % 6]
        tab = page[y:y+20, 43:213].copy()
        assert tab[5, 157, 2] > 200
        originals.append(tab)
    blank = originals[0].copy()
    blank[1:18,6:158] = blank[1:18,157:158]
    book, buttons, strips = legacy_pack.utility(directory,calc,blank)
    sheet = np.zeros((992, 1024), "<u2")
    sheet[:576,:768] = pack(book)
    keypad = enlarge(lcd)
    keypad[:576,:768] = pack(buttons)
    # Three columns of nine 2x tabs. Separate rows prevent filtered bleed.
    for n,strip in enumerate(strips):
        x,y = 342*(n%3),580+46*(n//3)
        sheet[y:y+40,x:x+340] = pack(strip)
    def record(name,src,dst):
        path=local/"legacy"/"hud"
        src=Image.fromarray(src.astype("u1"))
        src.save(path/"source"/name)
        dst.save(path/"3x"/name)
        rows.append((name,"NDS ACG / "+name.split(".")[0],*src.size,*dst.size,
                     ("ImageGen · " if legacy_pack.hd else "")+"独立排字"))
    for i,page in enumerate([files,last]):
        preview=book.copy()
        for j,s in enumerate(strips[6*i:min(11,6*i+6)]):
            preview.paste(s.resize((509,60),Image.Resampling.LANCZOS),(130,101+65*j))
        record(f"files-{i+1}.png",page,preview)
    record("calculator.png",calc,buttons)
    for i,label in enumerate(legacy_pack.TAB_NAMES):
        record(f"tab-{i:02d}-{label}.png",originals[i],strips[i])
    if legacy_pack.hd:
        icon=Image.open(legacy_pack.work/"input"/"launcher.png").convert("RGB")
        icon=icon.resize((32,32),Image.Resampling.NEAREST)
        icon.save(local/"legacy/hud/source/launcher.png")
        legacy_pack.master("launcher").resize((48,48),legacy_pack.LZ).save(
            local/"legacy/hud/3x/launcher.png")
        rows.append(("launcher.png","NDS ACG / 启动图标",32,32,48,48,"ImageGen · SMDH"))
    return swizzle(keypad,8), swizzle(sheet,8)


def build():
    from device_art import build_controls
    build_controls()
    artdir = local / "legacy" / "hud"
    for part in ("source", "3x", "detail"):
        (artdir / part).mkdir(exist_ok=True, parents=True)
    rows = []
    empty, held, book = (sprites(n) for n in (2, 4, 37))
    first = [story.d(t) for t in script("a01")[2] if t.startswith(b"^")]
    assert len(first) == 9
    held[164:188, 4:28] = item("^フォトフレーム")
    for step, layer in [(2, empty), (4, held), (37, book)]:
        verify(step, layer)
    data = bytearray()
    header = ["#pragma once"]

    def put(name, pixels):
        assert pixels.any(), name
        out = scale(pixels, name, "NDS ACG / HUD", rows)
        header.append(f"#define HUD_{name} {len(data)//2}, {out.shape[1]}, {out.shape[0]}")
        data.extend(out.tobytes())

    # Both captures share the ship backdrop, with the menu hidden in history.
    shown, hidden = (lower(local / "reference" / f"ds{n}.png")[176:, :56]
                     for n in ("5786", "History"))
    mask = (shown != hidden).any(axis=2)
    assert 350 < mask.sum() < 650
    r, g, b = (shown >> 3).transpose(2, 0, 1)
    put("MENU", np.where(mask, 0x8000 | r | (g << 5) | (b << 10), 0))
    lcd, sheet = tools_art(rows)
    (local / "tool-pages.bin").write_bytes(lcd.tobytes() + sheet.tobytes())
    put("ITEM_OFF", empty[4:20, 4:60])
    put("ITEM", held[4:20, 4:60])
    put("FILE_OFF", empty[4:20, 200:256])
    put("FILE", book[4:20, 200:256])
    put("MAP", empty[174:190, 211:251])
    put("LEFT", empty[74:122, 4:20])
    put("RIGHT", empty[74:122, 240:256])
    put("BACK", held[176:192, 106:154])
    db = json.loads((local / "campaign.json").read_text(encoding="utf8"))
    # The PC cable layer covers the lab shelf. DS handles the pickup and
    # conditional dialogue in the shelf script. Keep action numbering stable.
    for label, obj in (("LAB_SHELF", "機器の棚"), ("LAB_CABLE", "電源ケーブル")):
        index, = (j for j, row in enumerate(db["actions"])
                  if db["tokens"][row[0]] == "~B21" and
                  db["tokens"][row[1]] == "@home_04" and row[5] == obj)
        header.append(f"#define HUD_{label} {index}")
    # Identify the second machine by the DS script, not its position in a table.
    slot_ids = []
    for label, name in (("SLOT_TRAY", "配当受け取り口"), ("SLOT_CARD", "２のカード")):
        index, = (j for j, row in enumerate(db["actions"])
                  if db["tokens"][row[0]] == "~B12" and
                  db["tokens"][row[1]] == "@スロット２番機" and row[5] == name)
        slot_ids.append(f"#define HUD_{label} {index}")
    for label, token in (("EXIT_PANEL", "@出口ロック装置"), ("LID", "@蓋開いた"),
                         ("OPEN234", "@ロック解除234"), ("OPEN567", "@ロック解除567")):
        slot_ids.append(f"#define HUD_{label} {db['tokens'].index(token)}")
    (local / "slot_ids.h").write_text("\n".join(slot_ids)+"\n", encoding="ascii")
    names = first + [db["tokens"][i[1]] for i in db["items"]]
    header.append(f"#define HUD_ITEMS {len(data)//2}")
    header.append(f"#define HUD_COUNT {len(names)}")
    distinct = {}
    for i, name in enumerate(names):
        pixels = item(name)
        unique = distinct.setdefault(pixels.tobytes(),len(distinct))
        data.extend(scale(pixels, f"icon-{i:03d}", "NDS ACG / " + name[1:], rows, unique).tobytes())
    if legacy_pack.hd:
        assert len(distinct)==129 and len(names)==141
    with (artdir / "inventory.csv").open("w", newline="", encoding="utf-8-sig") as stream:
        csv.writer(stream).writerows([
            ["file","source","width","height","new_width","new_height","processing"], *rows
        ])
    (local / "room-hud.bin").write_bytes(data)
    (local / "room_hud.h").write_text("\n".join(header) + "\n", encoding="ascii")
    print("Verified DS room HUD and", len(names), "item slots")


if __name__ == "__main__":
    build()
