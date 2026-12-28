"""Compile the post-M10 episodes, door checkpoint metadata and room polygons."""

import io
import json
import re
import struct
from save_layout import save_version

import numpy as np
from data import res, rom, root, script, story
from extra import normalize_line, styled
from PIL import Image, ImageFont
from room import shapes
from stairs import ds_table
from world_assets import episodes, local, rooms


def compile_world(ctx, existing):
    emit, array, extend, blob, token, textbuf = [
        ctx[x] for x in ("emit", "array", "extend", "blob", "token", "textbuf")
    ]
    lines, ops, tokens, voices, font = [
        ctx[x] for x in ("lines", "ops", "tokens", "voices", "font")
    ]
    resource = ctx["resource"]

    def get(path):
        return resource(path.lower()) or resource(path)

    def define(name, val):
        emit(f"#define {name} {val}")

    def ints(name, values):
        emit("static const int " + name + "[]={" + ",".join(map(str, values)) + "};")

    def bank(kind):
        data = json.loads((local / (kind + ".json")).read_text(encoding="utf8"))
        define(kind.upper() + "_SIZE", str(data["size"]) + "u")
        define(kind.upper() + "_TAG", str(data["tag"]) + "u")
        return data

    world = bank("world")
    audio = bank("speech")
    assert world["size"] < 0x30000000 and audio["size"] < 0x70000000
    # Use a separate UI bitmap range. No control labels depend on the NDS font encoding.
    labels = {}
    node_font = ImageFont.truetype("C:/Windows/Fonts/simsun.ttc", 16)

    def label(s, face=font):
        if s not in labels:
            im = Image.new("1", (256, 20))
            mask = face.getmask(s, mode="1")
            w, h = mask.size
            if w > 256 or h > 20:
                raise ValueError(f"UI label too large: {s!r} ({w}x{h})")
            if w and h:
                im.paste(Image.frombytes("L", mask.size, bytes(mask)), (0, (20 - h) // 2))
            labels[s] = blob(np.packbits(np.asarray(im), bitorder="little").tobytes())
        return labels[s]

    from device_tables import devices

    devices(ints, label)
    ui = res.meta("ui")
    sea = (root.parent / "999-Nonary-Integrator/native/sea.h").read_text(
        encoding="utf8"
    )

    def graph(k):
        body = re.search(r" " + k + r"\[\]\[\d\]=\{(.+?)\};", sea)[1]
        return json.loads("[" + body.replace("{", "[").replace("}", "]") + "]")

    node = graph("points")
    assert len(node) == len(ui["nodes"]) == 63
    array(
        "Node",
        "nodes",
        [(*p, label(ui["zh"][i], node_font), label(ui["zh"][76 + i], node_font))
         for i, p in enumerate(node)],
    )
    array("Choice", "paths", graph("edges"))
    crew = json.loads("[" + re.search(r" crew\[\]=\{(.+?)\};", sea)[1] + "]")
    assert len(crew) == len(node)
    ints("flowCrew", crew)
    heads = []
    for im in res.heads(ctx["pc"], (ctx["off"], ctx["idx"]), rom, True):
        if not isinstance(im, Image.Image):
            im = Image.open(io.BytesIO(im)).convert("RGB").crop((24, 1, 154, 131))
        im = im.resize((42, 42), Image.Resampling.LANCZOS)
        r, g, b = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
        heads.append(
            blob(
                (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype("<u2").tobytes()
            )
        )
    assert len(heads) == 9
    ints("flowHeads", heads)
    for i, s in enumerate(
        [
            "分支地图",
            "未到达",
            "已到达",
            "确认回到此处？未保存的进度将丢失",
            "方向键选节点   A 跳转   B 返回",
            "A 确认跳转   B 取消",
            "SELECT 分支地图",
            "调查",
            "手持",
            "道具",
            "组合",
            "尚未取得道具",
            "L 道具   R 记录   SELECT 分支地图",
            "A 手持   X 组合   Y 查看   B 返回",
            "不能组合",
            "地图与记录",
            "未取得楼层地图",
            "房间标记",
            "A 转动   X 交换   L 重置   B 返回",
            "A 弹奏   L 重置   B 返回",
            "A 输入   X 确定   L 重置   B 返回",
            "机关尚未接入   B 返回",
            "结局已记录   A 返回标题",
            "已取得地图",
            "输入有误",
            "已取得文件",
            "B 返回   SELECT 分支地图",
            "A 调查   B 后退",
            "未记录现场",
            "此记录不可用",
            "十字键移动   A 调查   B 后退",
            "A 选择   B 取消",
            "R 文件与地图",
            "L 切换面板",
            "按 A 继续",
            "地图",
            "文件",
            "档案",
            "A 查看   B 返回",
            "A 返回",
        ]
    ):
        define("W_UI_" + str(i), label(s))
    for name in ["A 层", "B 层", "C 层", "E 层", "底层"]:
        label(name)
    ints("deckNames", [label(x) for x in ("A 层", "B 层", "C 层", "E 层", "底层")])
    ints("digitLabels", [label(str(i)) for i in range(100)])
    ints("pianoNames", [label(i) for i in ["C", "D", "E", "F", "G", "A", "B", "C+"]])
    for name, params in [
        ("a51_anagram", [("DRAW_BOXPNL", 81), ("DRAW_STARTPNL", 81)]),
        ("b12_slot", [("ANSWER", 3)]),
    ]:
        _, funcs, strings, *_ = story.parse(
            rom.getFileByName("bg/minigame/" + name + "/action.fsb")
        )
        text = " ".join(
            story.desc(b, strings)
            for fn, seq in funcs
            if fn.startswith(b"?_main")
            for _, b in seq
        )
        values = {
            key: int(value) for key, value in re.findall(r"\?(\w+) (\d+)\.0 20", text)
        }
        for key, count in params:
            ints("game_" + key, [values[key + "_" + str(i)] for i in range(count)])
    for i, name in enumerate(
        (
            "数字根",
            "输入三张卡",
            "选择一张卡",
            "依次停止滚轮",
            "停下",
            "重新开始",
            "方向键移动   A 填数   X 清除",
            "已通关",
            "存档",
            "B 返回   L 重置",
            "按 A 调查",
            "按 A 跳转",
            "按 A 确认",
            "A 选择   X 确定   B 返回",
            "选择道具",
            "新获得",
            "L 重置   B 返回",
            "触摸选择",
            "取下",
            "道具详情",
            "同行成员",
            "九人名单",
            "A 停下   L 重置   B 返回",
            "A 填数   X 清除   L 重置   B 返回",
            "数独",
            "已完成",
            "地图记录",
            "未取得文件",
            "文件一览",
        )
    ):
        define("W_EXT_" + str(i), label(name))
    for name in (
        "a11_trickingpicture",
        "b11_piano",
        "a12_inputdevice",
        "a21_inputdevice",
        "a32_inputdevice",
        "c21_inputdevice",
    ):
        _, f, s, *_ = story.parse(
            rom.getFileByName("bg/minigame/" + name + "/action.fsb")
        )
        q = " ".join(
            story.desc(b, s) for fn, o in f if fn.startswith(b"?_main") for _, b in o
        )
        vals = {k: int(v) for k, v in re.findall(r"\?([\w_]+) (\d+)\.0 20", q)}
        for k, num in [
            ("BEGIN_ANGLE", 3),
            ("BEGIN_LINE", 3),
            ("ANSWER", 16),
            ("SND_ALLOC_KEYBOARD", 8),
        ]:
            if name[:3] in ("a11", "b11") and k + "_0" in vals:
                ints("w" + k, [vals[k + "_" + str(i)] for i in range(num)])
        if name[:3] in ("a21", "c21"):
            define("W_PIN_" + name[:3].upper(), vals["ANSWER"])
        if name[:3] == "a32":
            define(
                "W_PIN_A32",
                int("".join(str(vals["ANSWER_" + str(i)]) for i in range(8))),
            )
        if "RIGHT_ANSWER" in vals:
            define("W_PIN_" + name[:3].upper(), vals["RIGHT_ANSWER"])

    def sprite(name, width, height):
        group, stem = name.split("/")
        path = "/bg/minigame/" + group + "/resource/" + stem
        im = Image.open(io.BytesIO(get(path + ".png") or get(path + ".dds"))).convert(
            "RGBA"
        )
        im = im.resize((width, height), Image.Resampling.LANCZOS)
        r, g, b, a = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
        return blob(
            (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype("<u2").tobytes()
            if a.min() > 128
            else np.where(a > 127, ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3) | 1, 0)
            .astype("<u2")
            .tobytes()
        )

    ints(
        "tileArt",
        [sprite("a11_trickingpicture/$pnl" + str(i), 84, 84) for i in range(3)],
    )
    define("W_SCORE", sprite("b11_piano/bg_score", 384, 109))
    for name, p in world["assets"].items():
        if name.startswith("*"):
            define("W_" + name[1:].upper(), 0x50000000 + p)
    names, _, string = ds_table("chara", 20)
    ir = []
    speakers = []
    questions = []
    events = []
    chapters = []
    choices = []
    views = []
    layers = []
    hits = []
    coords = []
    picture = []
    variables = []
    actions = []
    items = []
    recipes = []
    auto = []
    firstOp = len(ops)
    firstVoice = len(voices)
    firstLine = len(lines)
    define("WORLD_OP", firstOp)
    define("WORLD_LINE", firstLine)
    origin = len(tokens)

    def var(key):
        if key not in variables:
            variables.append(key)
        return variables.index(key)

    by_tag = {
        s.split("_")[0].lower(): i
        for i, s in enumerate(ui["nodes"])
        if s.endswith(("_novel_1", "_novel_0")) or s == "PreA"
    }
    by_tag.update(
        {
            s[:3].lower(): i
            for i, s in enumerate(ui["nodes"])
            if s.endswith("d_escape_start")
        }
    )
    by_tag.update(m20a=15, m30a=26, preb=-1, prea=-1)
    sym = {n: token("~" + story.d(script(n)[5]).split(".")[0]) for n in episodes}
    for n in episodes:
        define("EP_" + n.upper(), sym[n])

    def here():
        return firstOp + len(ir)

    # Match the DS branch map's late story entries. The VM often jumps
    # over the DEBUG label, so record a threshold for the first stable page.
    replay = {
        "m40a": "DEBUG_M40a_090_000",
        "abad": "DEBUG_Abad_040_040",
        "bbad": "DEBUG_Bbad_030_020",
        "ced1": "DEBUG_Ced1_060_010",
        "aed3": "DEBUG_Aed3_030",
    }
    plates = {}
    for n in episodes:
        body, funcs, strings, *_ = script(n)
        sid = sym[n]
        start = len(lines)
        for i, (speaker, t) in enumerate(body):
            who = story.d(speaker)
            k = 0
            if clip := audio["clips"].get(f"{n}:{i}"):
                k = len(voices)
                voices.append((0x10000000 + clip[0], clip[1]))
            lines.append((textbuf(normalize_line(t)), k, int(who == "&NOVEL")))
            if b"\x87Sn" in t:
                auto.append(start + i)
            if who not in plates:
                entry = (0, 0, 0)
                if who in names and who not in ("&NOVEL", "&HERO", "&Q"):
                    raw = string(names[who] + 4)
                    entry = (
                        textbuf(raw),
                        len(re.findall(rb"[\x80-\xff].|.", raw)),
                        token(story.d(string(names[who] + 8))),
                    )
                plates[who] = entry
            speakers.append(plates[who])
        ordinal = 0
        jumps = {}
        targets = {}
        fix = []
        for fn, seq in funcs:
            name = story.d(fn)
            if name.startswith("~") and name.endswith(".MapIn"):
                chapters.append(
                    (
                        sid,
                        here(),
                        by_tag.get(n, -1),
                        var("$PASS_STAGE_" + n.upper()) if n in rooms else -1,
                    )
                )
            if name.startswith("@"):
                base, act = name.split(".", 1)
                if base == "@ITEM":
                    if act not in ("MapIn", "MapStart"):
                        items.append(
                            (sid, token("^" + act), here(), label(translate(act)))
                        )
                elif base.startswith("@~"):
                    recipes.append((sid, token(base[5:]), token("^" + act), here()))
                elif act != "MapIn":
                    nav = {"MapStart": -1, "左": 1, "右": 2, "下": 3, "上": 4}.get(
                        act, 0
                    )
                    actions.append(
                        (sid, token(base), here(), label(translate(act)), nav, act)
                    )
            for a, b in seq:
                c, v = b[0], 0
                jumps[a] = here()
                if c == 13:
                    t = story.desc(b, strings)
                    if b[1] == 240:
                        c, v = 100, int(float(t))
                    elif t.startswith("$"):
                        c, v = 101, 20000 + var(t)
                    else:
                        c, v = (102 if t.startswith("?") else 100), token(t)
                elif c == 47:
                    v = start + ordinal
                    ordinal += 1
                    if body[ordinal - 1][0] == b"&Q":
                        if ordinal > 1 and body[ordinal - 2][0] == b"&Q":
                            continue
                        end = ordinal
                        while end < len(body) and body[end][0] == b"&Q":
                            end += 1
                        assert end > ordinal and body[end - 1][1].startswith(
                            b"\x81\x88"
                        ), (n, ordinal, body[end - 1])
                        c, v = 48, 4 + len(questions)
                        questions.append((start + ordinal - 1, end - ordinal))
                        choices.append((n, v))
                elif c == 52:
                    key = story.desc(b, strings)
                    targets[key] = here()
                    if key.startswith(("EV_", "BASE_")):
                        events.append((sid, token(":" + key), here()))
                    if replay.get(n) == key:
                        define("REPLAY_" + n.upper(), here())
                    continue
                elif c == 51:
                    c, v = 53, story.desc(b, strings)
                    fix.append((len(ir), v))
                elif c in (53, 55):
                    v = a + 3 + struct.unpack_from("<h", b, 1)[0]
                    fix.append((len(ir), v))
                elif c == 48:
                    c = 38
                elif c in (37, 40, 50):
                    continue
                else:
                    assert c in [
                        1,
                        7,
                        15,
                        18,
                        21,
                        22,
                        26,
                        27,
                        28,
                        29,
                        30,
                        31,
                        32,
                        35,
                        36,
                        38,
                        39,
                        43,
                        44,
                    ], (n, c)
                ir.append((c, v))
        for j, dest in fix:
            ir[j] = (ir[j][0], (targets if isinstance(dest, str) else jumps)[dest])
        assert ordinal == len(body)
        if n in rooms:
            compile_room(
                n, sid, world, token, get, views, layers, actions, coords, hits
            )
    assert len(chapters) == len(episodes)
    # The first door prompt precedes an optional follow-up in M20, and the
    # M30 script contains two unrelated questions after the branch.
    for n, offset in [("m20a", 2), ("m30a", 3)]:
        define(
            "QUESTION_" + n.upper(), [i for name, i in choices if name == n][-offset]
        )
    define("WORLD_QUESTIONS", len(questions))
    extend("ops", ir)
    extend("questions", questions)
    extend("clips", voices[firstVoice:])
    extend("lines", lines[firstLine:])
    extend("speakers", speakers)
    extend("styled", styled(episodes, ctx["glyphmap"], blob))
    assert auto == sorted(auto)
    ints("worldAuto", auto)
    tracks = []
    for key, (p, count) in world["tracks"].items():
        if key in tokens[:origin]:
            continue
        tracks.append(
            (
                token(key),
                -0x40000000 - p,
                count,
                2 if "_BGM_" in key else int(key.endswith("_LOOP")),
            )
        )
    extend("tracks", tracks)
    ints(
        "pianoClips",
        [
            token(":SE_B11D_PIANO_" + k)
            for k in ["C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5"]
        ],
    )
    cast = []
    parts = []
    for key, (width, p, size, pieces) in world["actors"].items():
        who, num = key.rsplit(":", 1)
        who = token(who)
        if (who, int(num)) in existing:
            continue
        cast.append(
            (who, int(num), width, p + 0x40000000, size, len(existing) * 7 + len(parts))
        )
        parts.extend(pieces)
    extend("poses", cast)
    extend("parts", parts)
    for name, p in world["assets"].items():
        if name.startswith(":"):
            picture.append((token(name), 0x50000000 + p))
    for k in tokens:
        if k.startswith(":") and "/" in k:
            folder, leaf = k[1:].lstrip("#").split("/", 1)
            p = world["assets"].get(folder.lower() + "/" + leaf)
            if p:
                picture.append((token(k), 0x50000000 + p))
    array("Choice", "worldScenes", picture)
    array("Episode", "episodes", chapters)
    array("Event", "events", events)
    # Keep the stable DS action indices independent of generated item hot spots.
    order = sorted(range(len(actions)), key=lambda i: actions[i][2] < 0)
    reidx = {old: new for new, old in enumerate(order)}
    hits = [
        (view, layer, reidx[act], start, count)
        for view, layer, act, start, count in hits
    ]
    actions = [actions[i] for i in order]
    array(
        "RoomAction",
        "roomActions",
        [
            (id, key, start, label(translate(act)) if not text else text, nav)
            for id, key, start, text, nav, act in actions
        ],
    )
    required = []
    for id, key, start, text, nav, act in actions:
        req = -1
        if id == sym["a21"] and act in ("ルーシー", "ルーシー完成", "ルーシー入れ替え"):
            req = token("@ルーシーベッド■" + act)
        required.append(req)
    ints("requiredView", required)
    array("RoomItem", "roomItems", items)
    array("Recipe", "recipes", recipes)
    array("RoomView", "roomViews", views)
    array("RoomLayer", "roomLayers", layers)
    array("Point", "roomPoints", coords)
    array("Hit", "roomHits", hits)
    ints("casinoCardIds", [token("^" + i + "のカード") for i in "２３４５６７８"])
    define("W_RESTART", token("~A01b"))
    for i, t in enumerate(tokens):
        if t.startswith("?") and i >= origin and re.fullmatch(r"\?\w+\.\w+", t):
            define("F_" + t[1:].replace(".", "_"), i)
        if t.startswith("~") and "_" in t:
            define("MINI_" + t[1:].upper(), i)
    for k in [
        "___r",
        "NOVEL_ROOT_A1",
        "NOVEL_ROOT_B1",
        "NOVEL_M10A_SUUJIKON",
        "FILE_ESC_A01_0",
        "PASS_STAGE_A01",
        "FLASH_RESULT",
        "ESCAPE_TU_MAP",
        "FILE_ENABLE",
        "FLASH_ANSWER_PATTERN",
        "NOVEL_ED_B1",
    ]:
        define("WV_" + k, var("$" + k))
    groups = []
    for k in "ABCE":
        fn, seq = next(
            (fn, o)
            for fn, o in script("common")[1]
            if fn == ("~Common.MapFlag" + k + "deck").encode()
        )
        values = [
            var(story.desc(b, script("common")[2]))
            for _, b in seq
            if b[:2] == b"\r\xf4"
        ]
        groups.append(values)
    assert [len(x) for x in groups] == [4, 6, 7, 2]
    array("Deck", "decks", [(len(x) - 1, x[0], *x[1:]) for x in groups])
    ints("localVars", [i for i, k in enumerate(variables) if k.startswith("$_")])
    ints(
        "endingVars",
        [var("$NOVEL_ED_" + key) for key in ("A1", "A2", "AD1", "B1", "BD1", "C1")],
    )
    # Collect only files unlocked by the original script. LostFiles is called
    # by the story and also clears maps and individual room flags.
    _, common, strings, *_ = script("common")
    clear = next(seq for fn, seq in common if fn == b"~Common.LostFiles")
    ints(
        "lostVars",
        [var(story.desc(o, strings)) for _, o in clear if o[:2] == b"\r\xf4"],
    )
    book = ctx["book"]

    def word(at):
        return struct.unpack_from("<I", book, at)[0]

    def text(at):
        return book[at : book.index(0, at)]

    docs = []
    flags = []
    titles = []
    for ptr in range(word(4), word(8) - 16, 16):
        key = text(word(ptr)).decode("ascii")
        if not key.startswith("$FILE_ESC_"):
            continue
        pos = word(ptr + 12)
        rows = []
        while word(pos):
            raw = text(word(pos))
            pos += 4
            # The ACG glyphs are encoded as one or two bytes.
            codes = re.findall(rb"[\x80-\xff].|.", raw, re.DOTALL)
            for offset in range(0, max(1, len(codes)), 25):
                rows.append(textbuf(b"".join(codes[offset : offset + 25])))
        assert 0 < len(rows) <= 11, key
        flags.append(var(key))
        titles.append(textbuf(text(word(ptr + 4))))
        docs.append((len(rows), "{" + ",".join(map(str, rows)) + "}"))
    ints("recordFlags", flags)
    ints("recordTitles", titles)
    array("FilePage", "records", docs)
    define("RECORD_HELP", label("左右翻页   B 返回   Y 计算器"))
    define("W_VARIABLES", len(variables))
    version = save_version(
        "WORLD", ops + ir, tokens, lines, chapters, variables, actions, views,
        items, questions, list(existing), [row[:2] for row in cast], picture
    )
    define("W_VERSION", f"{version}u")
    debug = {
        "actions": actions,
        "items": items,
        "vars": variables,
        "tokens": tokens,
        "chapters": chapters,
        "choices": choices,
        "episodes": sym,
        "views": views,
    }
    (local / "campaign.json").write_text(
        json.dumps(debug, ensure_ascii=False), encoding="utf8"
    )
    print(
        "World",
        len(ir),
        "ops",
        len(lines) - firstLine,
        "lines",
        len(voices) - firstVoice,
        "voices",
        len(views),
        "room views",
        len(hits),
        "polygons",
        len(variables),
        "vars",
    )


def translate(name):
    words = {
        "マッチ": "火柴",
        "燭台": "烛台",
        "火星の鍵": "火星钥匙",
        "燭台の鍵": "烛台钥匙",
        "ドレッサーの鍵": "梳妆台钥匙",
        "燃える燭台": "点燃的烛台",
        "カーテン": "窗帘",
        "水の入った壷": "装水的花瓶",
        "壷": "花瓶",
        "ソファ": "沙发",
        "通路の扉": "通道门",
        "入り口": "入口",
        "寝室の扉": "卧室门",
        "マッチ箱": "火柴盒",
        "丸テーブル": "圆桌",
        "譜面のひょう紙": "乐谱封面",
        "暖炉": "壁炉",
        "テーブル": "桌子",
        "椅子": "椅子",
        "タペストリー": "挂毯",
        "上": "向前",
        "下": "返回",
        "右": "向右",
        "左": "向左",
        "ピアノ": "钢琴",
        "絵画": "挂画",
        "バスタブ": "浴缸",
        "ドライアイス": "干冰",
        "ペットボトル": "塑料瓶",
        "丈夫な紐": "绳子",
        "砥石": "磨刀石",
        "包丁": "菜刀",
        "土星のカードキー": "土星门卡",
    }
    return words.get(
        name,
        name.replace("譜面プレート", "乐谱")
        .replace("プレート", "拼板")
        .replace("額縁", "画框")
        .replace("ベッド", "床")
        .replace("ドレッサー", "梳妆台")
        .replace("戸棚", "柜子")
        .replace("扉", "门")
        .replace("クローゼット", "衣柜"),
    )


def compile_room(n, sid, world, token, get, views, layers, actions, coords, hits):
    for key, p in world["assets"].items():
        if not key.startswith(n + "/"):
            continue
        name = key[4:]
        base = token("@" + name.split("■")[0])
        pic = token("@" + name)
        # Some variants (especially surgery) have their own complete DS
        # handler set. Other variants only replace the base view's picture.
        if any(a[0] == sid and a[1] == pic and a[4] == -1 for a in actions):
            base = pic
        elif n == "a21" and name.startswith("ルーシーベッド■ルーシー"):
            base = token("@ルーシーベッド■ルーシー")
        index = len(views)
        views.append((sid, pic, base, 0x50000000 + p))
        acts = {a[5]: i for i, a in enumerate(actions) if a[0] == sid and a[1] == base}
        keys = [key] + [
            k for k in world["layers"] if k.startswith((key + "@", key + "^"))
        ]
        for k in keys:
            layer = -1
            if k != key:
                layer = len(layers)
                layers.append(
                    (
                        index,
                        token(k[len(key) :]),
                        0x40000000 + world["layers"][k][0],
                        world["layers"][k][1],
                    )
                )
            placed = None
            if "^" in k:
                obj = k.split("^")[1]
                # The drain has a scripted "see card underwater" action and
                # a distinct pickup on the drained picture with the same name.
                if obj not in acts or (n == "c21" and obj == "カードキー２"):
                    placed = len(actions)
                    actions.append((sid, base, -token("^" + obj), 0, 0, obj))
                    acts[obj] = placed
            try:
                for a, uniq, path in shapes(get("/bg/" + k + ".dat")):
                    if placed is not None:
                        a = obj
                    if a not in acts:
                        continue
                    points = np.rint(np.asarray(path) * [320 / 512, 240 / 384]).astype(
                        int
                    )[sorted(uniq)]
                    if len(points) >= 3:
                        hits.append((index, layer, acts[a], len(coords), len(points)))
                        # PC stores neutral valves in the open panel background.
                        # Reuse the hub hit area even when no turned layer is on.
                        if n == "c21" and re.search("@バルブ[１-６]右$", k):
                            hits.append((index, -1, acts[a], len(coords), len(points)))
                        coords.extend(points.tolist())
            except (AssertionError, ValueError, IndexError, struct.error):
                print("No PC polygon", k)
