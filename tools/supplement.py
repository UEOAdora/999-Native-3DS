"""Native room presentation built only from the player's local copies."""

import io
import json
import re
import struct
import zlib
from pathlib import Path

import numpy as np
from cinema import blocks
from clue_art import MEMO, acg_model, add_clues
from data import rom, script, story
from extra import parse_model
from legacy_art import add_legacy
from PIL import Image, ImageDraw, ImageFont
from scene_bank import add_sequences
from world_assets import local, open_pc, sd

PLANS = {
    "a11": "２等船室",
    "a12": "厨房",
    "a21": "手術室",
    "a31": "海図室と操舵室",
    "a32": "船長室と通信室",
    "a41": "書庫",
    "a42": "ゼロの書斎",
    "b11": "１等船室",
    "b12": "カジノバー",
    "b21": "実験室",
    "b31": "蒸気機関室",
    "b32": "貨物室",
    "c21": "シャワー室",
    "c31": "監禁室",
    "c32": "拷問室",
}
PLATES = {
    "a21_lucyjohn": "bg_johnlucy",
    "a31_telegraph": "bg_telegraph",
    "a31_helm": "bg_helm",
    "a32_morse": "bg_morsepaper",
    "a41_bookshelf": "bg_bookshelf",
    "a41_cylinderlock": "bg_cylinderhint",
    "a41_password": "bg_passwordmoniter",
    "a42_cross": "bg_sample",
    "a42_helm": "bg_seamap",
    "a42_morse": "subscreen",
    "a42_nonarygame": "bg_nonarygame",
    "b12_slot": "bg_upperbackground",
    "b12_baccarat": "bg_baccarat",
    "b31_gear": "bg_ditch",
    "b32_lockingdevice1": "subscreen",
    "b32_lockingdevice2": "subscreen",
    "b32_oshiguruma": "bg_torisetu",
    "c31_panel": "subbackground",
    "c32_brainwaves1": "bg_sample",
    "c32_brainwaves2": "bg_sample_00",
}


def strings(name):
    data = rom.getFileByName("etc/" + name + ".dat")

    def u(i):
        return struct.unpack_from("<I", data, i)[0]

    def text(i):
        pos = u(i)
        return data[pos : data.index(0, pos)]

    for ptr in range(u(4), u(8), 8):
        if not u(ptr):
            break
        yield text(ptr).decode("ascii"), u(ptr + 4), u(ptr + 12) - 4, text


def layouts(name):
    data = rom.getFileByName("bg/minigame/" + name + "/action.fld")

    def u(i):
        return struct.unpack_from("<I", data, i)[0]

    def text(i):
        return data[u(i) : data.index(0, u(i))]

    tags = {}
    for i in range(u(u(4)), u(u(4) + 4) - 39, 40):
        if u(i) != 0xFFFFFFFF:
            tags[u(i)] = (text(i + 28) or text(i + 24)).decode("cp932")
    priorities = {}
    entries = {}
    for i in range(8, len(data) - 24, 4):
        if (
            not 16 <= u(i) < u(u(4))
            or u(i + 16) != 1
            or u(i - 8) not in tags
            or not 0 < u(i + 20) < len(data) - 52
        ):
            continue
        key = tags[u(i - 8)]
        if text(i):
            entries[text(i).decode("cp932")] = key
        elif key.startswith("./resource/"):
            priorities[key.split("/")[-1]] = u(u(i + 20))
    return entries, priorities


def inspection_data():
    labels, poses = {}, {}
    item_data = rom.getFileByName("etc/item.dat")
    for _, start, end, text in strings("item"):
        for i in range(start, end, 32):
            key = story.d(text(i))
            labels[key] = text(i + 8)
            # The last four fx32 values are the starting quaternion (x,y,z,w).
            q = struct.unpack_from("<4i", item_data, i + 16)
            if abs(sum(v*v for v in q) - 4096**2) > 4 * 4096:
                raise ValueError(f"Bad inspection pose at {i} for {key}")
            poses[key] = q
    return labels, poses


def build():
    import os
    db = json.loads((local / "campaign.json").read_text(encoding="utf8"))
    tokens = db["tokens"]
    movies = json.loads((local / "cinematics.json").read_text())
    out = ["// local-art " + os.getenv("NATIVE999_HD", "none")]

    def macro(k, v):
        out.append(f"#define {k} {v}")

    def table(kind, k, rows):
        out.append(f"static const {kind} {k}[]={{")
        for row in rows:
            out.append(
                "{" + ",".join(map(str, row)) + "},"
                if isinstance(row, (list, tuple))
                else str(row) + ","
            )
        out.append("};")

    macro("CINEMATICS_SIZE", str(movies["size"]) + "u")
    macro("CINEMATICS_TAG", str(movies["tag"]) + "u")
    macro("SEEK_ALIAS", tokens.index(":seekawayout_010"))
    table(
        "Film",
        "campaignFilms",
        [
            (tokens.index(":" + n), str(pos) + "u", count, a, s)
            for n, (pos, count, a, s) in movies["clips"].items()
        ],
    )
    table(
        "Choice",
        "filmTargets",
        [(tokens.index(":" + n), mask) for n, mask in movies["targets"].items()],
    )
    kan = rom.getFileByName("etc/kanji.dat")
    font = {
        int.from_bytes(kan[i : i + 2], "little"): struct.unpack_from("<11H", kan, i + 8)
        for i in range(16, 98236, 30)
    }
    glyphs = []
    chars = {}
    runs = []

    def glyphtext(raw):
        pos = len(runs)
        for code in re.findall(rb"[\x80-\xff].|.", raw, re.DOTALL):
            k = int.from_bytes(code, "big")
            if k not in chars:
                chars[k] = len(glyphs)
                glyphs.append(font.get(k, (0,) * 11))
            runs.append(chars[k])
        return pos, len(runs) - pos

    labels, poses = inspection_data()
    staff = []
    rolls = []
    for key, start, end, text in strings("staff"):
        pos = len(staff)
        y = 240
        for i in range(start, end, 4):
            row = text(i)
            if row.startswith(b"[E]"):
                break
            if row.startswith(b"[S]"):
                continue
            if row.startswith(b"[L]"):
                y += int(row[3:]) // 2
                continue
            role = row.startswith(b"[A]")
            span = glyphtext(row[3:] if role else row)
            staff.append((y, int(role), *span))
            y += 23
        rolls.append((tokens.index(":" + key), pos, len(staff) - pos, y))
    table("StaffLine", "staffLines", staff)
    table("Roll", "rolls", rolls)
    get, fh, _, _ = open_pc()
    bank = bytearray(16)

    def put(b):
        bank.extend(bytes(-len(bank) % 4))
        pos = len(bank)
        bank.extend(b)
        return pos

    # Keep the wipe ID stable across independent UI/model rebuilds.
    def picture(path):
        data = get(path + ".dds") or get(path + ".png")
        if not data:
            raise ValueError(path)
        return Image.open(io.BytesIO(data)).convert("RGBA")

    add_sequences(tokens, picture, put, table)
    models = []
    for _, key, _, _ in db["items"]:
        item = tokens[key]
        name = item[1:].replace("予備", "β備")
        raw = get("/item/" + name + ".b3d")
        tex, mesh, faces = acg_model(name, raw) if name == MEMO else parse_model(raw)
        models.append(
            (put(tex + mesh), len(tex) + len(mesh), faces, *glyphtext(labels[item]), *poses[item])
        )
    table("RoomModel", "roomModels", models)
    macro("INSPECTION_POSE_COUNT", len(models))
    macro("MODEL_BYTES", max(r[1] for r in models))
    common = script("common")[0]

    # The common script wraps both notices in color tags and a cursor.
    def plain_notice(raw):
        assert raw.startswith(b"\x87SC4") and raw.endswith(b"\x87SC0\x81\xa5")
        return glyphtext(raw[4:-6])

    table("Clip", "awardLines", [plain_notice(line[1]) for line in common[:2]])
    camera = rom.getFileByName("etc/camera.dat")
    sections = []
    for room, start, end, text in strings("camera"):
        n = room.lower()
        if n not in PLANS:
            continue
        assert (end - start) % 24 == 0
        for pos in range(start, end, 24):
            view = tokens.index("@" + story.d(text(pos + 8)))
            x, y, angle = struct.unpack_from("<3i", camera, pos + 12)
            assert 0 <= x < 256 and 0 <= y < 192 and 0 <= angle < 8
            sections.append(
                (
                    db["episodes"][n],
                    view,
                    story.d(text(pos + 4)),
                    x,
                    y,
                    angle,
                    *glyphtext(text(pos)),
                )
            )
    assert len(sections) == 277
    table("unsigned short", "dsText", runs)
    table(
        "Glyph", "dsCharacters", [["{" + ",".join(map(str, r)) + "}"] for r in glyphs]
    )

    def background(path):
        im = picture(path)
        if im.size != (960, 544):
            assert im.width <= 960 and im.height <= 544, (path, im.size)
            base = Image.new("RGBA", (960, 544), (5, 13, 22, 255))
            base.alpha_composite(im, ((960 - im.width) // 2, (544 - im.height) // 2))
            im = base
        return 0x74000000 + put(blocks(im.tobytes()))

    table(
        "Choice",
        "roomPlans",
        [
            (db["episodes"][n], background("/bg/topview/" + name))
            for n, name in PLANS.items()
        ],
    )
    # Some rooms have multiple floors and sub-rooms with separate plans.
    maps = {
        name: background("/bg/topview/" + name)
        for name in sorted({row[2] for row in sections})
    }
    assert len(maps) == 28
    table(
        "MapView",
        "mapViews",
        [(room, view, maps[asset], *data) for room, view, asset, *data in sections],
    )
    device = []
    for n, k in PLATES.items():
        id = next(i for i, t in enumerate(tokens) if t.lower() == "~" + n)
        device.append((id, background("/bg/minigame/" + n + "/resource/" + k)))
    table("Choice", "devicePictures", device)
    entries, _ = layouts("c31_panel")
    table(
        "int",
        "panelLetters",
        [ord(entries["s_pnl" + str(i)][-1]) - 65 for i in range(9)],
    )
    for n, keys, kind in [
        ("room", ["move_left", "move_center", "move_right"], "moveIcons"),
        ("a51_anagram", ["bg_anagram"], "finalPortrait"),
        ("a41_bookshelf", ["icon_" + i + "book" for i in "enop"], "spines"),
        ("b12_slot", ["clover", "heart", "dia"], "suits"),
        ("b31_gear", ["$plate_gold", "$plate_silver", "$plate_copper"], "gears"),
    ]:
        # System.MoveIcon stores the direction as 0, 1, 2 in the DS script.
        order = {key: i for i, key in enumerate(keys)} if n == "room" else layouts(n)[1]
        rows = []
        for name in sorted(keys, key=order.get):
            im = picture("/bg/minigame/" + n + "/resource/" + name.lstrip("$"))
            r, g, b, a = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
            rgb = np.where(a > 50, ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3) | 1, 0)
            print(kind, name, order.get(name), im.size)
            rows.append((im.width, im.height, put(rgb.astype("<u2").tobytes())))
        table("Sprite", kind, rows)
    ui = ImageFont.truetype("C:/Windows/Fonts/simsun.ttc", 14)
    # These concise UI labels only replace investigation captions. Script
    # dispatch and hit testing still use the DS names. Reject a changed order.
    keys = list(dict.fromkeys(a[5] for a in db["actions"] if a[4] == 0))
    if zlib.crc32("\n".join(keys).encode()) != 0x6C0B8805:
        raise ValueError(
            "Update the investigation label mapping for this script layout"
        )
    zh = (
        Path(__file__)
        .with_name("objects_zh.txt")
        .read_text(encoding="utf8")
        .splitlines()
    )
    assert len(zh) * 10 == len(keys) and all(len(row.split()) == 10 for row in zh)
    objects = dict(zip(keys, " ".join(zh).split()))
    chars = {}
    widths = []
    shapes = []
    names = []
    indices = []
    for action in db["actions"]:
        label = (
            objects[action[5]]
            if action[4] == 0
            else {-1: "", 1: "向左", 2: "向右", 3: "返回", 4: "向上"}[action[4]]
        )
        start = len(indices)
        for c in label:
            if c not in chars:
                chars[c] = len(chars)
                im = Image.new("1", (16, 20))
                ImageDraw.Draw(im).text((0, 0), c, 1, font=ui)
                widths.append(round(ui.getlength(c)))
                shapes.append(
                    np.packbits(np.array(im), axis=1, bitorder="little")
                    .view("<u2")
                    .ravel()
                    .tolist()
                )
            indices.append(chars[c])
        width = sum(widths[x] for x in indices[start:])
        assert width < 160
        names.append((start, width))
    assert len(indices) < 65536
    table("unsigned short", "objectLetters", indices)
    table("unsigned char", "objectWidths", widths)
    out.append("static const unsigned short objectBits[][20]={")
    out.extend("{" + ",".join(map(str, rows)) + "}," for rows in shapes)
    out.append("};")
    out.append("typedef struct {unsigned short start, width;} ObjectTitle;")
    table("ObjectTitle", "objectCaptions", names + [(len(indices), 0)])

    def tag(k, title):
        assert ui.getlength(title) <= 320, (k, title)
        im = Image.new("1", (320, 20))
        ImageDraw.Draw(im).text((0, 0), title, 1, font=ui)
        pixels = np.array(im)
        width = np.nonzero(pixels)[1].max() + 1
        bits = np.packbits(pixels, bitorder="little").ravel()
        table("unsigned char", k, [str(width & 255), str(width >> 8), *map(str, bits)])

    for k, v in {
        "previewHelp": "方向键旋转   A 调查   X 放大   B 返回",
        "holdHelp": "A 手持",
        "combineHelp": "X 组合",
        "inspectKey": "Y 查看",
        "backKey": "B 返回",
        "sudokuHelp": "点选方格，再点数字",
        "exploreHelp": "L道具  R文件  X地图  Y计算器  SELECT流程图",
        "resetKey": "L 重置",
        "actionKey": "A 选择",
        "inputKey": "A 输入",
        "submitKey": "X 确认",
        "swapKey": "X 交换",
        "undoKey": "Y 撤销",
        "upKey": "A 增加",
        "downKey": "X 减少",
        "rotateKey": "A 旋转",
        "clearKey": "X 清除",
        "stopKey": "A 停下",
        "pianoKey": "A 弹奏",
        "moveKey": "方向键移动",
        "movePrompt": "轻触箭头或按 A 前进    B 取消",
        "toggleKey": "A 切换",
        "swapOnlyKey": "A 交换",
        "eraseHelp": "清除",
        "goldHelp": "金盘",
        "silverHelp": "银盘",
        "copperHelp": "铜盘",
        "rotateHelp": "拖动旋转   X 放大   A 调查   B 返回",
        "creditHelp": "按 A 或 B 跳过演职员表",
        "gearHelp": "X 换层",
        "panelHelp": "A 放置或取下",
        "roomPlanHelp": "房间俯视图",
        "slotHelp": "选择停止顺序",
        "inspectHelp": "查看",
        "backHelp": "返回",
        "detailHelp": "调查",
        "zoomHelp": "缩放",
        "staffHelp": "制作人员",
        "confirmHelp": "确定",
    }.items():
        tag(k, v)
    # Six system pages reflect the port's actual controls. The other four
    # reference pages and all acquired files use the original NDS glyphs.
    guides = [
        [
            "调查",
            "轻触物件，或用摇杆选择后按 A。",
            "十字键上切换手持道具，下打开菜单。",
            "点两侧箭头转身，按 B 离开近景。",
            "L 道具    R 文件    X 地图    Y 计算器",
            "START 存档    SELECT 流程图",
        ],
        [
            "剧情",
            "按 A 或点触显示整句，再按一次继续。",
            "按上查看记录，按 B 返回。",
            "影片播放期间无法跳过。",
        ],
        [
            "道具",
            "点选道具，按 A 拿在手上。",
            "按 X 后选另一件道具组合。",
            "按 Y 查看模型，拖动或用方向键旋转。",
            "查看时按 X 缩放，按 A 调查。",
        ],
        [
            "文件",
            "方向键选择，按 A 阅读，按 B 返回。",
            "点选条目可直接展开。",
            "已取得的文件跟随当前剧情进度。",
        ],
        [
            "地图",
            "按 X 查看所在分区及朝向。",
            "按 R 后按 X 查看楼层与房间记录。",
            "按 B 返回调查，按 R 切换到文件。",
        ],
        [
            "计算器",
            "点数字和运算符，按等号显示结果。",
            "点数字根键查看非负整数的数字根。",
            "按 L 退格，按 X 清空，按 R 除。",
            "按 B 或 Y 返回调查。",
        ],
        *[[f"参考资料   {i} / 4"] for i in range(1, 5)],
    ]
    for j, g in enumerate(guides):
        for i, title in enumerate(g):
            tag(f"handbook{j}_{i}", title)
    out.append("static const unsigned char *const handbook[][7]={")
    for j, g in enumerate(guides):
        assert len(g) < 7
        out.append("{" + ",".join(f"handbook{j}_{i}" for i in range(len(g))) + "},")
    out.append("};")
    for k, v in {
        "filesKey": "R 文件",
        "pageHelp": "上一项          B 目录          下一项",
        "fileHelp": "A 阅读    X 地图    B 返回",
        "mapHelp": "R 文件    B 返回    Y 计算器",
        "libraryHelp": "文件与操作指南",
        "deckHelp": "地图与记录",
    }.items():
        tag(k, v)
    macro("CLUE_MEMO", tokens.index("^" + MEMO))
    add_clues(get, picture, put, table)
    # Append last so previous scene IDs (including wipes) are still valid.
    add_legacy(get, db, put, table, macro)
    fh.close()
    crc = zlib.crc32(bank[16:])
    tag = zlib.crc32("\n".join(out).encode(), crc)
    struct.pack_into("<4I", bank, 0, 0x3154534E, tag, len(bank), crc)
    macro("EXHIBITS_TAG", str(tag) + "u")
    macro("EXHIBITS_SIZE", str(len(bank)) + "u")
    path = sd / "native999-exhibits.bin"
    tmp = path.with_suffix(".partial")
    tmp.write_bytes(bank)
    tmp.replace(path)
    (local / "supplement.h").write_text("\n".join(out) + "\n", encoding="utf8")
    print(
        "Models",
        len(models),
        "rooms",
        len(PLANS),
        "puzzles",
        len(device),
        "staff",
        len(staff),
        "bytes",
        len(bank),
    )


if __name__ == "__main__":
    build()
