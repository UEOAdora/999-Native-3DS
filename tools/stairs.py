"""Append the DS post-cabin script. Only the small VM tables live in the 3DSX."""

import io
import re
import struct
import subprocess
import zlib

import numpy as np
from cinema import blocks
from cinema import pc as movie_frames
from data import rom, script, story
from extra import normalize_line, styled
from media import track_pcm
from save_layout import save_version
from PIL import Image, ImageDraw


# PC-specific lines inserted between these cues prevented the common aligner
# from matching the DS broadcast. Pair each DS page with its own JP clip.
def overrides():
    ids = {
        41: "A01e_020_080_01_00",
        44: "A01e_020_080_04_10",
        244: "A01e_060_060_05_00",
    }
    for page, first, indices in [
        (80, 189, (2, 3)),
        (90, 191, (1, 2, 3)),
        (100, 194, (1, 2, 3, 4)),
        (110, 198, (1, 2, 3)),
        (130, 203, (1, 2, 3, 4)),
    ]:
        for i, cue in enumerate(indices):
            ids[first + i] = f"A01e_050_{page:03}_{cue:02}_00"
    return ids


def ds_table(name, stride):
    buf = bytes(rom.getFileByName("etc/" + name + ".dat"))

    def read(a):
        return struct.unpack_from("<I", buf, a)[0]

    def string(a):
        return buf[read(a) : buf.index(0, read(a))]

    pos = read(4)
    rows = {}
    while read(pos):
        rows[story.d(string(pos))] = pos
        pos += stride
    return rows, read, string


def layouts(pc, off, index, decode):
    # Atlas descriptors are SIR1 entries. Match BOTH padded dimensions and
    # the exact occupied extent to avoid confusing similarly sized expressions.
    result = {}
    for key, entry in index.items():
        size = entry[2]
        if size not in (128, 240, 320, 352):
            continue
        pc.seek(off + entry[0])
        buf = decode(pc.read(size), key)
        if buf[:4] != b"SIR1" or buf[20:24] != b"base":
            continue
        p = struct.unpack_from("<I", buf, 4)[0]
        parts = {}
        while s := struct.unpack_from("<I", buf, p)[0]:
            name = buf[s : buf.index(0, s)].decode("ascii")
            parts[name] = struct.unpack_from("<6i", buf, p + 8)
            p += 32
        w, h = (max(a[j] + a[j + 2] for a in parts.values()) for j in range(2))
        result.setdefault(((w + 15) & ~15, (h + 15) & ~15, w, h), []).append(parts)
    return result


def actor_sheet(im, metadata):
    key = im.size + im.getbbox()[2:]
    candidates = metadata.get(key, [])
    assert len(candidates) == 1, (key, len(candidates))
    parts = candidates[0]
    width = 1 << (im.width - 1).bit_length()
    if im.height > 1024:
        width = 1024
    # Keep the native PC texels. Repack the tall mouth atlas in two columns.
    rects = []
    regions = []
    x = y = column = 0
    for name in ["base", "mouth1", "mouth2", "mouth3", "eye1", "eye2", "eye3"]:
        if name not in parts:
            rects.append((0,) * 6)
            continue
        sx, sy, w, h, dx, dy = parts[name]
        if y + h > 1024:
            x += column
            y = column = 0
        assert x + w <= width and y + h <= 1024
        regions.append((x, y, im.crop((sx, sy, sx + w, sy + h))))
        rects.append((x, y, w, h, dx, dy))
        y += h
        column = max(column, w)
    h = (max(y + layer.height for _, y, layer in regions) + 7) & ~7
    canvas = Image.new("RGBA", (width, h))
    for x, y, layer in regions:
        canvas.paste(layer, (x, y))
    r, g, b, a = np.asarray(canvas, dtype=np.uint16).transpose(2, 0, 1)
    rgb = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 100)
    morton = rgb.reshape(h // 8, 2, 2, 2, width // 8, 2, 2, 2).transpose(
        0, 4, 1, 5, 2, 6, 3, 7
    )
    return width, morton.astype("<u2").tobytes(), rects


def portraits(cast, resource, metadata, token, store, array, extend, previous):
    table, read, string = ds_table("pose", 8)
    poses = []
    pieces = []
    ranges = dict(previous)
    existing = len(previous) * 7
    for who, index in sorted(cast):
        if (token(who), index) in previous:
            continue
        # 50 is the alternate entrance, 200 a corner close-up.
        role = read(table[who] + 4)
        name = string(role + 12 * (index % 50)).decode("ascii")
        im = Image.open(io.BytesIO(resource("/cha/" + name + ".png"))).convert("RGBA")
        if name == "yotuba_akire" and im.size == (400, 624):
            # This atlas has an opaque backing behind its facial cells. Its
            # occupied extent differs from the standard transparent sheets.
            key = im.size + im.getbbox()[2:]
            metadata.setdefault(
                key,
                [
                    dict(
                        base=(0, 0, 386, 472, 234, 89),
                        **{
                            f"eye{k + 1}": (0, 472 + k * 28, 63, 28, 392, 185)
                            for k in range(3)
                        },
                        **{
                            f"mouth{k + 1}": (0, 556 + k * 22, 31, 22, 408, 221)
                            for k in range(3)
                        },
                    )
                ],
            )
        w, raw, parts = actor_sheet(im, metadata)
        pos = store(raw)
        ranges[(token(who), index)] = (pos, len(raw))
        poses.append((token(who), index, w, pos, len(raw), existing + len(pieces)))
        pieces.extend(parts)
    if previous:
        extend("poses", poses)
        extend("parts", pieces)
    else:
        array("Pose", "poses", poses)
        array("Part", "parts", pieces)
    return ranges


def compile_stairs(*args):
    # Compile in order. Later banks can reuse earlier poses and films.
    # Never renumber an earlier episode: RAM saves refer to the table offsets.
    previous = {}
    movie_ids = set()
    for bank, (name, prefix, count) in enumerate(
        [
            ("a01e", "STAIRS", 254),
            ("m10a", "HALL", 843),
            ("a11b", "A11B", 185),
            ("b11b", "B11B", 147),
        ]
    ):
        previous = compile_episode(
            *args,
            previous=previous,
            bank=bank,
            code_name=name,
            prefix=prefix,
            count=count,
            movie_ids=movie_ids,
        )

    return previous


def compile_episode(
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
    metadata,
    *,
    previous,
    bank,
    code_name,
    prefix,
    count,
    movie_ids,
):
    hall = code_name == "m10a"
    door = bank >= 2
    bank_offset = bank * 0x10000000
    origin = len(tokens)
    first = len(lines)
    oldvoices = len(voices)
    emit(f"#define {prefix}_LINE {first}")
    emit(f"#define {prefix}_OP {len(ops)}")
    if bank:
        emit(f"#define {prefix}_BANK {bank_offset:#x}")
    else:
        emit(f"#define STAIRS_SCRIPT {token('~A01e')}")
        emit(f"#define NEXT_SCRIPT {token('~M10a')}")
        # A01b's original return path calls AutoSave and JumpScript after A01.
        ret = next(
            i + 3
            for i, op in enumerate(ops)
            if op == [102, token("?System.CallScript")]
            and ops[i + 2] == [100, token("~A01")]
        )
        assert ops[ret] == [36, 0] and ops[ret + 1] == [39, 0]
        emit(f"#define AFTER_ROOM {ret + 2}")
    pack = bytearray(16)

    def store(raw):
        pack.extend(bytes(-len(pack) % 4))
        pos = len(pack)
        pack.extend(raw)
        assert len(pack) < 0x10000000, (
            "story pack exceeds the address range of one SD bank"
        )
        return pos + bank_offset

    def sound(raw):
        return -store(raw)

    body, groups, strings, *_ = script(code_name)
    assert len(body) == count and len(groups) == 2
    custom = {
        "a01e": overrides(),
        "m10a": hall_overrides(),
        "a11b": {
            100: "A11b_030_100_03_10",
            157: "A11b_040_110_04_10",
            158: "A11b_040_110_05_10",
            181: "A11b_040_200_04_10",
            182: "A11b_040_200_04_10",
        },
    }.get(code_name, {})
    names, _, string = ds_table("chara", 20)
    plates = {}
    speakers = []
    for i, (key, text) in enumerate(body):
        who = story.d(key)
        cue = voice(code_name, i, sound, custom.get(i))
        if who in ("&NOVEL", "&Q", "&HERO"):
            assert not cue
            speakers.append((0, 0, 0))
        else:
            if not cue and not bank:
                assert text == b"\x81\x63" * 4 + b"\x81\xa5", i
            if who not in plates:
                raw = string(names[who] + 4)
                plates[who] = (
                    textbuf(raw),
                    len(re.findall(rb"[\x80-\xff].|.", raw)),
                    token(story.d(string(names[who] + 8))),
                )
            speakers.append(plates[who])
        if b"\x87Sw" in text:
            assert text.count(b"\x87Sw100") == 3
            emit(f"#define BELL_LINE {first + i}")
        lines.append((textbuf(normalize_line(text)), cue, int(who == "&NOVEL")))
    extend("clips", voices[oldvoices:])
    extend("lines", lines[first:])
    extend("styled", styled((code_name,), glyphmap, blob))
    if bank:
        extend("speakers", speakers)
    else:
        array("Speaker", "speakers", speakers)
        emit(f"#define PLAYER_ACTOR {token('&淳平')}")
    # A lowercase n suppresses the continue prompt during scripted action.
    auto = [first + i for i, (_, raw) in enumerate(body) if b"\x87Sn" in raw]
    if not door:
        key = "hallAuto" if hall else "automaticLines"
        emit("static const int " + key + "[]={" + ",".join(map(str, auto)) + "};")
    else:
        assert not auto
    film_names = []
    ir = []
    jumps = {}
    i = 0
    pics = {}
    cast = set()
    reads = []
    variables = ["$___r", "$NOVEL_M10A_SUUJIKON", "$NOVEL_ROOT_A1", "$NOVEL_ROOT_B1"]
    choices = []
    for a, b in groups[0][1]:
        jumps[a] = len(ops) + len(ir)
        c, v = b[0], 0
        if c == 13:
            name = story.desc(b, strings)
            if b[1] == 240:
                c, v = 100, int(float(name))
            elif name == "$DEBUG_SEL":
                c = 100
            elif hall and name in variables:
                c, v = 101, 10000 + variables.index(name)
            else:
                assert not name.startswith("$")
                c, v = (102 if name.startswith("?") else 100), token(name)
                # Preserve the legacy A01e bank layout. For M10a use the second
                # argument of BG.Picture, excluding similarly named movies.
                if bank:
                    background = (
                        len(ir) >= 3
                        and ir[-3][0] == 102
                        and tokens[ir[-3][1]] == "?BG.Picture"
                    )
                else:
                    background = re.match(
                        r":(?:A01[de]|passageD|bigstair|junpei_bangle)_?\w+", name
                    )
                if background and name not in pics:
                    # The PC version numbers the door clip and both stills 031.
                    path = "/bg/novel/" + pc_asset(name[1:])
                    im = Image.open(
                        io.BytesIO(resource(path + ".dds") or resource(path + ".png"))
                    ).convert("RGBA")
                    assert im.size in [(960, 544), (960, 1088)]
                    pos = store(
                        b"".join(
                            blocks(im.crop((0, y, 960, y + 544)).tobytes())
                            for y in range(0, im.height, 544)
                        )
                    )
                    pics[name] = pos
                    if im.height == 1088:
                        emit(f"#define TALL_BG (SCENE_BANK+{pos})")
        elif c == 1:
            assert ir[-1][0] == 100
            ir[-1][1] *= -1
            continue
        elif c == 22:
            assert ir[-2][0] == ir[-1][0] == 100
            rhs = ir.pop()
            ir[-1][1] -= rhs[1]
            continue
        elif c == 36:
            if (
                len(ir) >= 4
                and ir[-4][0] == 102
                and tokens[ir[-4][1]] == "?System.PlayMovie"
            ):
                name = tokens[ir[-2][1]][1:]
                if name not in movie_ids:
                    film_names.append(name)
                    movie_ids.add(name)
            if bank and len(ir) >= 9 and ir[-9] == [102, token("?Chara.SlideXY")]:
                cast.add((tokens[ir[-7][1]], ir[-6][1]))
            if len(ir) >= 6 and ir[-6][0] == 102 and tokens[ir[-6][1]] == "?Chara.In":
                cast.add((tokens[ir[-4][1]], ir[-3][1]))
            if (
                len(ir) >= 5
                and ir[-5][0] == 102
                and tokens[ir[-5][1]].startswith("?Call.CutIn_")
            ):
                cast.add((tokens[ir[-3][1]], ir[-2][1]))
        elif c == 47:
            v = first + i
            i += 1
            if body[i - 1][0] == b"&Q":
                # The last text record in a question is the DS cursor, never an answer.
                if i >= 2 and body[i - 2][0] == b"&Q":
                    continue
                end = i
                while end < len(body) and body[end][0] == b"&Q":
                    end += 1
                assert body[end - 1][1] == b"\x81\x88 "
                choices.append((v, end - i))
                c, v = 48, len(choices) - 1
        elif c in (53, 55):
            v = a + 3 + struct.unpack_from("<h", b, 1)[0]
        elif c in (37, 40, 50, 52):
            continue
        else:
            assert c in (26, 32, 35, 38, 39, 43, 44), c
        ir.append([c, v])
    assert i == len(body) and cast
    for op in ir:
        if op[0] in (53, 55):
            op[1] = jumps[op[1]]
    extend("ops", ir)

    if hall:
        assert [n for i, n in choices] == [3, 3, 4, 2]
        array("Question", "questions", choices)
        # The last &Q record is a cursor control. Its original graphic lives
        # in OBJ tiles 4..7, palette 15, not in the kanji font.
        obj = rom.getFileByName("etc/system_obj.dat")
        raw = rom.getFileByName("etc/system_obj_v.dat")
        header = struct.unpack_from("<I", obj, 4)[0]
        palettes = struct.unpack_from("<I", obj, header + 28)[0]
        assert b"question\x00" in obj and palettes == 0x6C0
        palette = (
            np.frombuffer(obj, "u1", 64, palettes + 15 * 64)
            .reshape(16, 4)
            .astype(np.uint16)
        )
        rgb = (
            (palette[:, 0] >> 3 << 11)
            | (palette[:, 1] >> 2 << 5)
            | (palette[:, 2] >> 3)
        )
        rgb[0] = 0
        packed = np.frombuffer(raw, "u1", 128, 4 * 32)
        indices = (
            np.stack((packed & 15, packed >> 4), axis=-1)
            .reshape(2, 2, 8, 8)
            .transpose(0, 2, 1, 3)
            .reshape(16, 16)
        )
        cursor = rgb[indices[1:11, :10]]
        assert np.count_nonzero(cursor) == 96
        emit(f"#define DS_POINTER {blob(cursor.astype('<u2').tobytes())}")
        emit(f"#define DOOR_FOUR {token('~A11b')}")
        emit(f"#define DOOR_FIVE {token('~B11b')}")
    if door:
        emit(f"#define {prefix}_ROOM {token('~' + code_name[:3].upper())}")
    assert len(film_names) == [0, 3, 4, 3][bank], film_names
    if film_names:
        if hall:
            assert film_names == ["bigstairB_exit_" + k for k in ("040", "020", "021")]
        movies(out, resource, array, token, sound, store, film_names, extend, door)
    portraits_by_id = portraits(
        cast, resource, metadata, token, store, array, extend, previous or {}
    )
    media = []
    for j, name in enumerate(tokens[origin:], origin):
        if name.startswith("?"):
            emit("#define F_" + name[1:].replace(".", "_") + f" {j}")
        elif name.startswith(
            (
                ":SE_",
                ":M05_BGM_",
                ":M19_BGM_",
                ":M08_BGM_",
                ":M16_BGM_",
                ":M17_BGM_",
                ":M18_BGM_",
            )
        ):
            pcm = track_pcm(resource("/sound/" + name[1:] + ".ogg"))
            loop = (
                "_BGM_" in name
                or name.endswith("_LOOP")
                or name == ":SE_GEN_BANGLE_TIC"
            )
            media.append((j, sound(pcm.tobytes()), len(pcm), int(loop)))
            emit(f"#define S_{name[1:]} {j}")
    extend("tracks", media)
    effects = {j: (-pos, n * 2) for j, pos, n, loop in media if n <= 320000}
    # Compile the resource order directly from the IR. Speculative reads
    # never execute or advance the VM and a missed prediction is harmless.
    for j, (code, arg) in enumerate(ir):
        item = None
        if code == 47 and (clip := lines[arg][1]):
            pos, n = voices[clip]
            item = (-pos, n * 2)
        if code == 102:
            fun = tokens[arg]
            a = ir[j + 2][1]
            if fun == "?BG.Picture":
                name = tokens[ir[j + 3][1]]
                item = (
                    pics[name],
                    1024 * 544 // 2 * (2 if name == ":passageD_000_00" else 1),
                )
            if fun in ("?Chara.In", "?Chara.SlideXY") or fun.startswith("?Call.CutIn_"):
                item = portraits_by_id[(a, ir[j + 3][1])]
            if fun == "?Sound.PlaySE":
                item = effects.get(a)
        if item:
            reads.append((len(ops) + j, *item))
    if bank:
        extend("upcoming", reads)
    else:
        array("ReadAhead", "upcoming", reads)
        emit("#define SCENE_BANK 0x10000000")
    emit(
        "static const int "
        + prefix.lower()
        + "Scenes[]={"
        + ",".join(f"SCENE_BANK+{pics[t]}" if t in pics else "-1" for t in tokens)
        + "};"
    )
    for j, name in enumerate(
        (
            [
                "二等舱 · 4 号门",
                "一等舱 · 5 号门",
                "返回标题",
                "按 X 返回选门",
                "读取选门记录",
                "暂无选门记录",
                "选门记录写入失败",
                "已保存选门记录",
            ]
            if bank == 2
            else []
        )
        if door
        else [
            "大楼梯 · 选门",
        ]
        if hall
        else [
            "序章 · 三等船舱 · 大楼梯",
            "脱出后剧情",
            "大楼梯",
            "按 A 返回标题",
            "缺少后续剧情资源",
            "请重新导入游戏资源",
        ]
    ):
        im = Image.new("L", (320, 20))
        ImageDraw.Draw(im).text((0, 0), name, 255, font=font)
        pos = blob(np.packbits(np.asarray(im) > 88, bitorder="little").tobytes())
        if not j:
            emit(f"#define {prefix}_LABELS {pos}")
    crc = zlib.crc32(pack)
    tag = zlib.crc32(repr((ir, lines[first:], speakers)).encode(), crc)
    if hall:
        tag = zlib.crc32(repr(choices).encode(), tag)
    emit(f"#define {prefix}_SIZE {len(pack)}u")
    emit(f"#define {prefix}_TAG {tag}u")
    version = save_version(
        prefix, ops + ir, tokens, lines, choices, list(portraits_by_id), sorted(pics.items())
    )
    emit(f"#define {prefix}_SAVE_VERSION {version}u")
    struct.pack_into("<4I", pack, 0, 0x3154534E, tag, len(pack), crc)
    if bank:
        print(
            code_name + " unvoiced dialogue pages:",
            [
                i
                for i, (w, t) in enumerate(body)
                if w not in (b"&Q", b"&HERO", b"&NOVEL") and not lines[first + i][1]
            ],
        )
    sd = next(out.glob("azahar-*/user/sdmc"))
    target = sd / ("native999-" + (code_name if bank else "stairs") + ".bin")
    pending = target.with_suffix(".partial")
    if not target.is_file() or target.read_bytes() != pack:
        pending.write_bytes(pack)
        pending.replace(target)
    print(
        code_name,
        len(ir),
        "ops",
        len(body),
        "lines",
        len(voices) - oldvoices,
        "voices",
        len(pics),
        "scenes",
        len(cast),
        "poses",
        len(media),
        "new tracks",
        len(pack),
        "SD bytes",
    )

    ops.extend(ir)
    return portraits_by_id


def pc_asset(name):
    return name.replace("passageB_exit_030", "passageB_exit_031")


def hall_overrides():
    # The DS uses the real name before adopting an alias. The common
    # aligner misses those lines and the three flashback announcements.
    ids = {
        33: "050_090_04",
        34: "050_090_05",
        36: "050_090_07",
        40: "050_110_01",
        41: "050_110_02",
        85: "060_060_01",
        87: "060_060_03",
        89: "060_060_05",
        94: "060_070_05",
        101: "060_070_12",
        102: "060_070_13",
        105: "060_080_01",
        147: "060_150_03",
        148: "060_150_04",
        155: "060_160_04",
        163: "060_170_03",
        217: "070_070_08",
        269: "080_060_05",
        270: "080_060_06",
        299: "080_130_01",
    }
    return {
        **{k: "M10a_" + v + "_00" for k, v in ids.items()},
        12: "M10a_050_040_03_10",
        13: "M10a_050_040_03_10",
        588: "M10a_110_190_01_10",
        737: "M10a_130_020_02_20",
    }


def movies(out, resource, array, token, sound, store, names, extend, append):
    clips = []
    for original in names:
        name = pc_asset(original)
        path = out / (name + ".avi")
        path.write_bytes(resource("/movie/" + name + ".avi"))
        pcm = subprocess.check_output(
            [
                "ffmpeg",
                "-v",
                "error",
                "-i",
                str(path),
                "-vn",
                "-ac",
                "1",
                "-ar",
                "24000",
                "-f",
                "s16le",
                "pipe:1",
            ]
        )
        pos = sound(pcm)
        raw = b"".join(movie_frames(name))
        count = len(raw) // (1024 * 544 // 2)
        assert 0 < count < 120 and abs(count * 1600 - len(pcm) // 2) < 4800
        clips.append((token(":" + original), store(raw), count, pos, len(pcm) // 2))
    if append:
        extend("hallFilms", clips)
    else:
        array("Film", "hallFilms", clips)
