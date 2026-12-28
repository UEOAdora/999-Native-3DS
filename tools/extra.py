"""A01 presentation assets. Keep these after the original VM image for old saves."""

import io
import struct
from PIL import Image, ImageDraw
import numpy as np
from data import script, story


def parse_model(b):
    def u(p):
        return struct.unpack_from("<I", b, p)[0]

    h = u(4)
    assert b[:4] == b"SIR0" and b[h : h + 4] == b"v102"
    tex = u(u(h + 20))
    pal = np.frombuffer(b, "<u2", 256, u(tex + 8))
    pixels = np.frombuffer(b, "u1", 128 * 128, u(tex + 12))
    palette = ((pal & 31) << 11) | ((pal & 992) << 1) | ((pal >> 10) & 31)
    faces = []
    for i in range(b[h + 14]):
        obj = u(u(h + 28) + 4 * i)
        axis = np.array(struct.unpack_from("<3h", b, obj + 4), dtype=float)
        assert min(axis) > 0
        assert struct.unpack_from("<H", b, obj + 22)[0] == 1
        group = u(u(obj + 24))
        p = u(group + 8)
        for _ in range(u(group + 4) & 65535):
            count = struct.unpack_from("<H", b, p)[0]
            assert count in (3, 4)
            p += 2
            face = np.frombuffer(b, "<i2", count * 8, p).reshape(count, 8).copy()
            if len(set(axis)) > 1:
                face[:, :3] = np.rint(face[:, :3] * axis / 4096)
            # Some mesh edges use the one-past texture coordinate.
            face[:, 6:] = np.clip(face[:, 6:], 0, 127)
            faces.append(face)
            p += count * 16
    coords = np.vstack(faces)[:, :3].astype(float)
    center = (coords.max(0) + coords.min(0)) / 2
    scale = 4096 / np.linalg.norm(coords - center, axis=1).max()
    packed = bytearray()
    for f in faces:
        f[:, :3] = np.rint((f[:, :3] - center) * scale)
        packed += struct.pack("<h", len(f)) + f.tobytes()
    return palette[pixels].astype("<u2").tobytes(), packed, len(faces)


def build(resource, emit, array, blob, glyphmap, font):
    items = [story.d(k)[1:] for k in script("a01")[2] if k.startswith(b"^")]
    models = []
    for name in items:
        texture, mesh, count = parse_model(resource("/item/" + name + ".b3d"))
        models.append((blob(texture), blob(mesh), count))
    array("Model", "models", models)
    print("Item meshes", len(models), "faces", sum(x[2] for x in models))
    # Original intermediate views, kept at 960x544. Store them separately from the save-indexed scenes.
    from cinema import blocks

    turn = []
    for i in range(1, 4):
        for j in range(1, 4):
            path = f"/bg/a01/home_0{i}-home_0{i % 3 + 1}#{j}.dds"
            im = Image.open(io.BytesIO(resource(path))).convert("RGB")
            assert im.size == (960, 544)
            tex = blocks(im.convert("RGBA").tobytes())
            turn.append((blob(tex), len(tex)))
    array("Clip", "panTiles", turn)
    sprites = []
    for key in (
        "novel/save",
        "novel/map_d",
        "novel/calc_d",
        "novel/file_d",
        "novel/menu",
        "room/x_map",
    ):
        group, name = key.split("/")
        im = Image.open(
            io.BytesIO(resource(f"/bg/minigame/{group}/resource/{name}.png"))
        ).convert("RGBA")
        r, g, b, a = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
        rgb = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 128)
        sprites.append((*im.size, blob(rgb.astype("<u2").tobytes())))
    array("Sprite", "systemSprites", sprites)
    keys = []
    for name in "jyuuji_right jyuuji_left b jyuuji_down a l r x y start".split():
        im = Image.open(
            io.BytesIO(
                resource("/bg/minigame/room/resource/system_btn_" + name + ".png")
            )
        ).convert("RGBA")
        r, g, b, a = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
        rgb = (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3) | 1) * (a > 100)
        keys.append((*im.size, blob(rgb.astype("<u2").tobytes())))
    array("Sprite", "buttonArt", keys)
    emit("#define STYLED_VERSION 2")
    array("TextInfo", "styled", styled(("a01b", "a01d", "a01"), glyphmap, blob))
    more_labels(emit, array, blob, font)


def normalize_line(t):
    if b"\x87Sw" not in t:
        return t
    # Half-width punctuation in the bell count. Keep the timed breaks
    # separate from the double-byte font stream.
    return (
        t.replace(b"\x87Sw100", b"")
        .replace(b"\xa5\xa5", b"\x81\x63" * 2)
        .replace(b"\xa1", b"\x81B")
    )


def styled(scripts, glyphmap, blob):
    # Store styled token streams separately. C4 and C0 delimit yellow instructional text.
    info = []
    assert len(glyphmap) < 4096
    closing = {
        int.from_bytes(c.encode("cp932"), "big") for c in "、。，！？：；」』）】〉》…"
    }
    for scriptname in scripts:
        yellow = False
        for who, t in script(scriptname)[0]:
            t = normalize_line(t)
            spans = []
            i = 0
            while i < len(t):
                if t.startswith(b"\x87S", i):
                    cmd = t[i + 2 : i + 3]
                    arg = t[i + 3 : i + 4]
                    i += 3
                    if cmd == b"C" and arg.isdigit():
                        yellow = arg == b"4"
                        i += 1
                    elif cmd == b"B" and b"A" <= arg <= b"J":
                        spans.append(0x4000 + arg[0] - 65)
                        i += 1
                    elif cmd == b"S" and arg.isdigit():
                        i += 1
                    continue
                if t.startswith(b"\x87R", i):
                    spans.append(0x2000)
                    i += 2
                    continue
                if t.startswith(b"\x81\xa5", i):
                    i += 2
                    continue
                n = 2 if t[i] >= 128 else 1
                code = int.from_bytes(t[i : i + n], "big")
                i += n
                spans.append(
                    glyphmap[code]
                    | (0x8000 if yellow else 0)
                    | (0x1000 if code in closing else 0)
                )
            assert len(spans) < 160
            info.append(
                (
                    blob(struct.pack("<%dH" % (len(spans) + 1), *spans, 0)),
                    len(spans),
                    int(who == b"&HERO"),
                )
            )
    return info


def more_labels(emit, array, blob, font):
    names = [
        "记录",
        "返回",
        "调查",
        "组合",
        "放下",
        "拖动旋转",
        "点选道具",
        "选择另一件道具",
        "没有更早的记录",
        "按 B 返回",
        "计算器",
        "数字根",
        "清空",
        "退格",
        "错误",
        "地图",
        "按键或触摸继续",
        "保存后回到标题？",
        "方向键翻阅   B 返回",
        "已持有",
        "道具",
        "上一页",
        "下一页",
        "选择道具",
        "重置视角",
        "←",
        "→",
        "↑",
        "↓",
    ] + list("0123456789+-×÷=.")
    # Controls on this port differ from the original touch-only shortcuts.
    assert len(names) == 45
    guides = [
        [
            "调查",
            "点下屏物件调查，点两侧箭头转身。",
            "近景点下方箭头或按 B 返回。",
            "摇杆选择，A 调查，上换道具，下菜单。",
            "L 道具    R 文件    X 地图",
            "取得文件后，按 Y 打开计算器。",
            "按 START 保存调查进度。",
        ],
        [
            "剧情",
            "轻触或按 A 显示整句，再按一次继续。",
            "按上查看最近的对白和旁白。",
            "在记录中按上下翻阅，按 B 返回。",
            "序章按下展开菜单，可选择存档。",
            "影片播放期间无法跳过。",
        ],
        [
            "道具",
            "点图标选择要拿在手上的道具。",
            "在模型上拖动，可以查看不同角度。",
            "按 R 或 A 调查，按 Y 放下。",
            "按 X 组合，再点另一件道具。",
            "组合中按 B 取消，按 L 或 B 返回。",
        ],
        [
            "文件",
            "调查时点右上角 FILE 或按 R。",
            "左右翻页，按 B 或 R 返回。",
            "第一页是密室中找到的文件。",
            "操作说明已按本版本的按键调整。",
        ],
        [
            "地图",
            "调查时点右下角地图或按 X。",
            "上屏显示当前房间和朝向。",
            "再点一次或按 B 返回调查。",
        ],
        [
            "计算器",
            "触摸数字和运算键，按等号查看结果。",
            "方向键移到按键上，按 A 输入。",
            "点数字根键查看非负整数的数字根。",
            "按 L 退格，按 X 清空。",
            "按 B 或 Y 返回调查。",
        ],
    ]
    array(
        "Clip",
        "guideLabels",
        [(545 + sum(map(len, guides[:j])), len(g)) for j, g in enumerate(guides)],
    )
    for g in guides:
        names.extend(g)
    emit("#define LABEL_EXECUTE " + str(500 + len(names)))
    names.extend(["执行", "确认组合", "轻触下屏或按 A 继续", "三等船舱", "已选中"])
    for j, t in enumerate(names):
        im = Image.new("L", (320, 20))
        ImageDraw.Draw(im).text((0, 0), t, 255, font=font)
        offset = blob(np.packbits(np.asarray(im) > 88, bitorder="little").tobytes())
        if not j:
            emit("#define EXTRA_LABELS " + str(offset))


def documents(book, emit, array, textbuf, glyph):
    def read(p):
        return struct.unpack_from("<I", book, p)[0]

    def raw(p):
        return book[p : book.index(0, p)]

    records = {raw(read(i)): i for i in range(read(4), read(8) - 16, 16)}
    # Six control pages are adapted to this build. Preserve the four NDS reference pages.
    docs = []
    for page in range(1, 5):
        p = read(records[f"$FILE_TUTORIAL_D{page}".encode()] + 12)
        rows = []
        while read(p):
            row = raw(read(p)).replace(b"\x87SBH", "Ｘ".encode("cp932"))
            assert len(row) <= 48 and b"\x87" not in row
            rows.append(textbuf(row))
            p += 4
        assert 0 < len(rows) <= 11
        docs.append((len(rows), "{" + ",".join(map(str, rows)) + "}"))
    emit("#define FILE_MESSAGE " + str(textbuf(script("common")[0][0][1])))
    array("FilePage", "filePages", docs)
    # keep the original glyph table stable for the versioned VM data
    array("Glyph", "fileGlyphs", glyph)
