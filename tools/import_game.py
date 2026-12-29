"""Compile the supplied ACG A01 scripts to a small, branch-preserving IR."""

import io
import os

import numpy as np
from data import re, res, rom, root, script, story, struct
from PIL import Image, ImageDraw, ImageFont

out = root / "local"
src = res.select_pc(root.parent / "ZETNG")
res.checkpc(src)
pc = src.open("rb")
off, idx = res.bank.load_archive_voice_index(pc)
data = bytearray()


def blob(b):
    data.extend(bytes(-len(data) % 4))
    start = len(data)
    data.extend(b)
    return start


def resource(path):
    name = path.encode("cp932")
    key = 0
    for v in name:
        key = (131 * key + (v & 223)) & 0x7FFFFFF
    key = key * 16 + (sum(name) & 15)
    if key not in idx:
        return
    a = idx[key]
    pc.seek(off + a[0])
    return res.crypt(pc.read(a[2]), key)


# PC archive slot for the single-screen movie corresponding to the two
# DS opening_ship streams. Keep its original frames for the SD video builder.
ship = idx[823261265]
pc.seek(off + ship[0])
ship_movie = res.crypt(pc.read(ship[2]), ship[1])
assert ship_movie.startswith(b"RIFF") and len(ship_movie) == 11004480
(out / "opening_ship_020.avi").write_bytes(ship_movie)
del ship_movie

# Keep the PC blocks intact through the legacy save-tag calculation.
# tiles.prepare then repacks them in place for the renderer.
sources = {}


def picture(path):
    path = path.lstrip("#")
    if path in sources:
        return sources[path]
    base = "/bg/" + ("" if "/" in path else "novel/") + path
    raw = resource(base + ".dds")
    if raw and raw[84:88] == b"DXT1":
        assert struct.unpack_from("<II", raw, 12) == (544, 960), path
        result = blob(b"DXT1" + raw[128 : 128 + 960 * 544 // 2])
    else:
        im = Image.open(io.BytesIO(raw or resource(base + ".png"))).convert("RGB")
        assert im.size == (960, 544), path
        r, g, b = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
        result = blob(
            b"RGB5"
            + (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype("<u2").tobytes()
        )
    sources[path] = result
    return result


# Keep the previous complete header if an optional presentation asset fails.
staging = out / "game.h.pending"
sections = []
table_ends = {}


def flush():
    staging.write_text("".join(sections), encoding="utf8")


def extend(name, rows):
    # Keep all original IDs and append the new rows only after the A01 save CRC.
    j = table_ends[name]
    assert sections[j].endswith("};\n")
    sections[j] = (
        sections[j][:-3]
        + "".join("{" + ",".join(map(str, x)) + "},\n" for x in rows)
        + "};\n"
    )


def emit(s):
    sections.append(s + "\n")


def array(t, n, rows):
    emit("static const " + t + " " + n + "[]={")
    for x in rows:
        emit("{" + ",".join(map(str, x)) + "},")
    table_ends[n] = len(sections)
    emit("};")


kan = rom.getFileByName("etc/kanji.dat")
ds_font = {
    int.from_bytes(kan[i : i + 2], "little"): struct.unpack_from("<11H", kan, i + 8)
    for i in range(16, 98236, 30)
}
glyph = [(0,) * 11]
glyphmap = {}


def textbuf(raw):
    raw = re.sub(rb"\x87S(?:[CS][0-9]?|n|.)|\x87R|\x81\xa5", b"", raw)
    a = []
    while raw:
        n = 2 if raw[0] >= 128 else 1
        k = int.from_bytes(raw[:n], "big")
        raw = raw[n:]
        if k not in glyphmap:
            glyphmap[k] = len(glyph)
            glyph.append(ds_font.get(k, (0,) * 11))
        a.append(glyphmap[k])
    return blob(struct.pack("<%dH" % (len(a) + 1), *a, 0))


bank = res.bank
bank.SAMPLE_RATE = 32728  # use the native 3DS DSP rate for the voice-only importer
mapping = res.meta("mapping")
plan = res.meta("plan")
voices = [(0, 0)]
language = os.environ.get("NATIVE999_VOICE", "jp")
if language not in ("jp", "en"):
    raise ValueError(language)
emit(f"#define VOICE_{language.upper()} 1")


def voice(n, i, store=blob, custom=None):
    v = mapping.get("scr/" + n + ".fsb", {}).get(str(i))
    if not v and not custom:
        return 0
    row = (
        plan[int(v[4:])]
        if not custom
        else {"pc_message_id": custom, "message_count": "1"}
    )
    parts = [
        bank.resolve_archive_message((off, idx), m, language)
        for m in bank.alignment_message_ids(row)
    ]
    pcm, _ = bank.compose_voice_pcm(
        pc, row, language, parts, np.zeros(round(bank.SAMPLE_RATE * 0.065), np.int16)
    )
    if language == "en":
        # English takes have different pauses. Preserve whole single-page
        # takes when the PC line cannot be cut cleanly between words.
        split = {"M10a_050_040_03_10": (12, 3.66),
                 "A11b_040_200_04_10": (181, 1.53)}
        if custom in split:
            first, seconds = split[custom]
            cut = round(bank.SAMPLE_RATE * seconds)
            pcm = pcm[:cut] if i == first else pcm[cut:]
        end = {"M10a_130_020_02_20": 2.53, "A11b_030_100_03_10": 2.06,
               "A11b_040_110_04_10": 1.57}
        if custom in end:
            pcm = pcm[:round(bank.SAMPLE_RATE * end[custom])]
    else:
        if custom == "A01e_020_080_04_10":
            # PC adds a reply to an extra question before the original DS line.
            pcm = pcm[round(bank.SAMPLE_RATE * 2.18) :]
        # Cut only at pauses in the JP takes. The DS splits a sentence in
        # two pages and omits the PC-only end of two later remarks.
        if custom == "M10a_050_040_03_10":
            cut = round(bank.SAMPLE_RATE * 2.37)
            pcm = pcm[:cut] if i == 12 else pcm[cut:]
        if custom == "M10a_110_190_01_10":
            pcm = pcm[: round(bank.SAMPLE_RATE * 2.0)]
        if custom == "M10a_130_020_02_20":
            pcm = pcm[: round(bank.SAMPLE_RATE * 2.97)]
        # Dialogue in the two versions differs. Remove additions after pauses,
        # and split the two-room request across the two DS text pages.
        if custom == "A11b_030_100_03_10":
            pcm = pcm[: round(bank.SAMPLE_RATE * 2.66)]
        if custom == "A11b_040_110_04_10":
            pcm = pcm[: round(bank.SAMPLE_RATE * 1.23)]
        if custom == "A11b_040_110_05_10":
            pcm = pcm[: round(bank.SAMPLE_RATE * 0.56)]
        if custom == "A11b_040_200_04_10":
            cut = round(bank.SAMPLE_RATE * 2.61)
            pcm = pcm[:cut] if i == 181 else pcm[cut:]
    assert 0 < len(pcm) <= 16 * bank.SAMPLE_RATE, (n, i, len(pcm))
    voices.append((store(pcm.tobytes()), len(pcm)))
    return len(voices) - 1


tokens = [""]
pics = {}
ops = []
lines = []
functions = []
actions = []


def token(s):
    if s not in tokens:
        tokens.append(s)
    return tokens.index(s)


def pic(s):
    if s not in pics:
        pics[s] = picture(s)
    return pics[s]


for n in ["a01b", "a01d", "a01"]:
    l, g, s, *_ = script(n)
    ordinal = 0
    for j, (name, seq) in enumerate(g):
        fn = story.d(name)
        if n == "a01":
            functions.append(len(ops))
            if 12 <= j < 132:
                scene, action = fn.split(".")
                if action == "MapIn":
                    pic("A01/" + scene[1:])
                elif action != "MapStart":
                    actions.append((token(scene), j, action))
        if n == "a01b" and j == 0:
            emit("#define INTRO 0")
        if n == "a01d" and j == 0:
            emit("#define MIRROR " + str(len(ops)))
        jumps = {}
        start = len(ops)
        for a, b in seq:
            c = b[0]
            v = 0
            jumps[a] = len(ops)
            if c == 47:
                who, t = l[ordinal]
                v = len(lines)
                lines.append(
                    (
                        textbuf(t),
                        voice(n, ordinal),
                        2 if story.d(who) == "&？？？" else int(who == b"&NOVEL"),
                    )
                )
                ordinal += 1
            if n == "a01b" and j == 0 and a < 3624:
                continue  # skip debug title selector for the verified ACG script
            if c == 13:
                if b[1] == 240:
                    c = 100
                    v = int(float(story.desc(b, s)))
                else:
                    t = story.desc(b, s)
                    v = token(t)
                    c = {"$": 101, "?": 102}.get(t[0], 100)
                    if t.startswith(":") and re.match(
                        r":#?A01/|:(?:A01[bd]|steerage|junpei_bangle|black)_", t, re.I
                    ):
                        pic(t[1:])
            elif c in [53, 55]:
                v = a + 3 + struct.unpack_from("<h", b, 1)[0]
            elif c not in [7, 15, 18, 21, 26, 27, 32, 35, 36, 38, 39, 43, 44, 47]:
                continue
            ops.append([c, v])
        for o in ops[start:]:
            if o[0] in (53, 55):
                o[1] = jumps[o[1]]
print(len(lines), len(voices) - 1, len(ops), len(pics), len(data))
emit("static const int functions[]={" + ",".join(map(str, functions)) + "};")
array("Op", "ops", ops)
array("Line", "lines", lines)
array("Clip", "clips", voices)
# First cabin document: preserve the translated lines from the DS file index.
book = bytes(rom.getFileByName("etc/file.dat"))
u32 = lambda a: struct.unpack_from("<I", book, a)[0]
rec = u32(4)
assert book[u32(rec) :].startswith(b"$FILE_ESC_A01_0")
refs = [u32(rec + 4)]
pos = u32(rec + 12)
while u32(pos):
    refs.append(u32(pos))
    pos += 4
emit(
    "static const int bookLines[]={"
    + ",".join(str(textbuf(book[x : book.index(0, x)])) for x in refs)
    + "};"
)
emit("#define BOOK_FLAG " + str(token("$FILE_ESC_A01_0")))
emit("#define BOOK_BG " + str(picture("file_esc_a01_0")))
emit("#define BAG_BG " + str(picture("minigame/item/resource/bg")))
emit("#define FILE_BG " + str(picture("minigame/file/resource/bg")))
legacy_glyphs = len(glyph)
array("Glyph", "glyphs", glyph)
# Reuse minigame parameters from the DS timeline initialization scripts.
for kind in ["suitcase", "cardlock"]:
    _, g, s, *_ = story.parse(
        bytes(rom.getFileByName("bg/minigame/a01_" + kind + "/action.fsb"))
    )
    seq = next(a for k, a in g if k.startswith(b"?_main"))
    q = " ".join(story.desc(b, s) for _, b in seq)
    for k, v in re.findall(
        r"\?(ANSWER(?:_RED_\d|_BLUE_\d)?|EACH_CARD_VALUE_\d|NUM_C_PLACE) (\d+)\.0 20", q
    ):
        emit("#define " + k + " " + v)
for t in list(tokens):
    if t.startswith("?"):
        emit("#define F_" + t[1:].replace(".", "_") + " " + str(token(t)))
for k, t in dict(
    RESULT="$FLASH_RESULT",
    PASS="$PASS_STAGE_A01",
    LOCK="$_lockingDevice",
    RED="$_redDialRelease",
    BLUE="$_blueDialRelease",
    CABIN="@home_01",
    NOVEL="~A01d",
    ROOM="~A01",
    CARDS="~A01_cardlock",
    REDKEY="^小さな鍵（赤）",
    BLUEKEY="^小さな鍵（青）",
    RSET="^赤いカードキーの束",
    BSET="^青いカードキーの束",
    PHOTO="^タイタニック号の写真",
    FRAME="^フォトフレーム",
    DRIVER="^ドライバー",
).items():
    emit("#define " + k + " " + str(token(t)))
for t in tokens:
    if t.startswith("@") and "■" in t:
        pic("A01/" + t[1:])
for k in list(pics):
    if k.startswith("A01/"):
        token("@" + k[4:])


def img(t):
    if t.startswith(":"):
        return pics.get(t[1:], -1)
    if t.startswith("@"):
        return pics.get("A01/" + t[1:], -1)
    return -1


from media import import_media

opening_pos, opening_size = import_media(
    resource, out, tokens, token, emit, array, blob
)
emit("static const int pictures[]={" + ",".join(str(img(t)) for t in tokens) + "};")
overlays = []
for name in rom.filenames.subfolder("bg/a01").files:
    if "@" not in name:
        continue
    key = story.d(name.encode("latin1"))[:-4]
    left, right = ["@" + t for t in key.split("@")]
    if left not in tokens or right not in tokens:
        continue
    base = "/bg/a01/" + key
    meta = resource(base + ".dat")
    raw = resource(base + ".dds")
    if not raw or not meta:
        continue
    x, y, w, h = struct.unpack_from("<4i", meta, struct.unpack_from("<I", meta, 4)[0])
    im = Image.open(io.BytesIO(raw)).convert("RGBA")
    assert im.size == (w, h)
    r, g, b, a = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
    rgb = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 128)
    overlays.append(
        (token(left), token(right), x, y, w, h, blob(rgb.astype("<u2").tobytes()))
    )
from room import build_room

build_room(
    resource,
    rom,
    actions,
    tokens,
    overlays,
    emit,
    array,
    blob,
    picture,
    [story.d(k)[1:] for k in script("a01")[2] if k.startswith(b"^")],
)
print("layers", len(overlays))
array("Layer", "layers", overlays)
maps = []
for j in range(1, 4):
    im = Image.open(out / "reference" / f"map{j}.png").convert("RGB")
    r, g, b = np.asarray(im, dtype=np.uint16)[:192].transpose(2, 0, 1)
    maps.append(
        blob(
            b"MAP0"
            + (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype("<u2").tobytes()
        )
    )
emit("static const int roomMaps[]={" + ",".join(map(str, maps)) + "};")
emit("#define CABIN2 " + str(tokens.index("@home_02")))
emit("#define CABIN3 " + str(tokens.index("@home_03")))
emit("#define COUNT " + str(len(tokens)))
(out / "actions.txt").write_text(
    "\n".join(str(j) + " " + a for _, j, a in actions), "utf8"
)
(out / "tokens.txt").write_text(
    "\n".join(str(i) + " " + s for i, s in enumerate(tokens)), "utf8"
)
array("Choice", "actions", [(t, j) for t, j, a in actions])
emit(
    "static const int is_back[]={"
    + ",".join(str(int(a == "下")) for _, _, a in actions)
    + "};"
)
labels = """公告板 桌子 管道 相框 椅子 洗手台 置物架 窗户 左转 右转 床一·下层 床一·上层 床一·中层 床一·梯子 床二·下层 床二·上层 床二·中层 灯 门锁 镜子 出口 左转 右转 衣柜 床二·下层 床二·上层 床二·中层 床二·梯子 蓝色行李箱 暖气炉 左转 右转 软木板 毛巾 相框 床二·中层 床柱 红字纸条 洗手台 置物架 返回 门锁 出口 返回 门锁 出口 返回 床一·下层 返回 蓝字纸条 枕头 床二·中层 床柱 返回 镜子 红色钥匙 帘子 衣柜 行李箱 挂杆和衣架 返回 搁板 行李箱 返回 红色卡片 转盘 箱体 返回 钥匙孔 行李箱 文件 返回 转盘 箱体 返回 钥匙孔 衣柜 螺丝刀 床二·下层 床二·中层 水壶 返回 蓝色行李箱 暖气炉 炉门 水壶 壶盖 返回 蓝色钥匙 暖气炉""".split()
assert len(labels) == len(actions)
ui = [
    "序章",
    "三等船舱",
    "淳平",
    "调查",
    "道具",
    "红色行李箱",
    "蓝色行李箱",
    "门锁",
    "脱出成功",
    "上下选择   A 调查   B 返回   X 道具",
    "方向键调整    A 确认    B 取消",
    "左右移动   A 选卡   X 验证   B 取消",
    "下一页",
    "原版脚本",
    "照片",
    "螺丝刀",
    "相框",
    "蓝色钥匙",
    "红色钥匙",
    "蓝色卡片",
    "蓝字纸条",
    "红色卡片",
    "红字纸条",
    "相框 ＋ 螺丝刀",
    "未持有道具",
    "第一间密室已完成",
    "从头开始",
    "三等船舱",
    "选择三张卡片",
    "A 继续",
    "日语配音",
    "系统设置",
    "返回调查",
    "上下选择    A 开始",
    "序章与三等船舱",
    "输入错误",
    "声音未就绪",
    "？？？",
    "START 确认",
    "道具栏   A 查看并拿在手上   B 返回",
    "脚本异常",
    "尚未取得文件",
    "确定",
    "重置",
    "文件",
    "点数字转动",
    "手持",
    "查看",
    "组合",
    "返回",
    "选择第二件道具",
    "无法组合",
    "放下",
    "请拉动手柄",
    "点钥匙开锁",
    "已选",
    "点道具手持",
    "继续游戏",
    "保存当前进度？",
    "确认保存",
    "取消",
    "存档成功",
    "保存失败",
    "暂无存档",
    "地图",
    "序章",
    "返回",
    "存档",
    "按 START 存档",
    "存档不兼容",
]
# Native-size CJK bitmap strikes keep adjacent strokes apart in 1-bit masks.
font = ImageFont.truetype("C:/Windows/Fonts/simsun.ttc", 14)
emit("#define UI_BITMAP_STRIKES 1")

for t in ui + labels:
    im = Image.new("L", (320, 20))
    ImageDraw.Draw(im).text((0, 0), t, 255, font=font)
    blob(np.packbits(np.asarray(im) > 88, bitorder="little").tobytes())
emit("#define UI_BASE " + str(len(data) - 800 * (len(ui) + len(labels))))
emit("#define LABEL_BASE " + str(len(ui)))
emit(
    "static const int items[]={"
    + ",".join(str(token(story.d(k))) for k in script("a01")[2] if k.startswith(b"^"))
    + "};"
)
for name in [
    "_redTrunkOpen",
    "_blueTrunkOpen",
    "_potOpen",
    "_openHeater",
    "_doorClose",
    "_file",
    "_lockingDeviceExp",
    "_checkCloset",
]:
    emit("#define V" + name + " " + str(tokens.index("$" + name)))
from save_layout import save_version

version = save_version(
    "A01", ops, tokens, lines, functions, actions, [img(t) for t in tokens]
)
emit(f"#define SAVE_VERSION {version}u")
from extra import build, documents

build(resource, emit, array, blob, glyphmap, font)
documents(book, emit, array, textbuf, glyph)

array(
    "Choice",
    "entries",
    [
        (tokens.index(story.d(k).split(".")[0]), i)
        for i, (k, seq) in enumerate(script("a01")[1])
        if 12 <= i < 132 and k.endswith(b".MapStart")
    ],
)
emit("#define FIRST_ROOM_LINE " + str(len(script("a01b")[0]) + len(script("a01d")[0])))
emit("#define V_intro " + str(tokens.index("$ESCAPE_TU_STARTING")))
# Sound-only edits preserve the size, offsets and compatibility tag of old saves.
import countdown

region = slice(opening_pos, opening_pos + opening_size)
data[region] = countdown.align(data[region])
emit(f"#define CLOCK_START {countdown.START}")
emit(f"#define CLOCK_STEP {countdown.STEP}")
# Keep the first nine digits at their legacy offsets. The HD ship needs
# a separate zero, while the DS movie already contains its own fade to zero.
opening = re.findall(
    b"\xff\xd8.*?\xff\xd9", (out / "reference/opening.mjpg").read_bytes(), re.S
)
assert len(opening) == 425


def clock_sprite(i):
    im = (
        Image.open(
            io.BytesIO(
                opening[countdown.START + countdown.STEP * i + countdown.STEP // 2]
            )
        )
        .crop((96, 64, 160, 128))
        .convert("RGB")
    )
    r, g, b = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
    pixels = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1
    return (64, 64, blob(pixels.astype("<u2").tobytes()))


array("Sprite", "clockDigits", [clock_sprite(i) for i in range(9)])
ticks, repeats = countdown.schedule(opening)
emit("static const unsigned short openingTicks[]={" + ",".join(map(str, ticks)) + "};")
emit(
    "static const unsigned char openingCopy[]={"
    + ",".join(map(str, repeats.astype(int)))
    + "};"
)
from tiles import prepare

prepare(data, sources.values(), overlays, blob)
from stairs import compile_stairs, layouts

prior_cast = compile_stairs(
    out,
    resource,
    emit,
    array,
    extend,
    blob,
    voices,
    voice,
    tokens,
    token,
    ops,
    lines,
    textbuf,
    glyphmap,
    font,
    layouts(pc, off, idx, res.crypt, primary=True),
)
from world import compile_world

compile_world(globals(), prior_cast)
# Append after all save-addressable blobs, including the later chapters.
extend("clockDigits", [clock_sprite(9)])
emit("#define CLOCK_HAS_ZERO 1")
emit(f"#define MAX_SPEECH {max(n for pos, n in voices)}")
extend("glyphs", glyph[legacy_glyphs:])
assert len(glyph) < 4096
pending = out / "assets.bin.pending"
pending.write_bytes(data)
flush()
pending.replace(out / "assets.bin")
staging.replace(out / "game.h")
pc.close()
