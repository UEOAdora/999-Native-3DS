"""Stream the campaign resources from two local SD banks, without embedding them in the executable."""

import io
import json
import re
import struct
import zlib

import numpy as np
from cinema import blocks
from data import res, rom, root, script, story
from media import track_pcm
from PIL import Image
from stairs import actor_sheet, ds_table, layouts, pc_asset

episodes = [
    f[:-4]
    for f in rom.filenames.subfolder("scr").files
    if f.endswith(".fsb")
    and (f[0] in "abcm" or f in ("prea.fsb", "preb.fsb"))
    and f[:-4]
    not in (
        "a01",
        "a01b",
        "a01d",
        "a01e",
        "m10a",
        "a11b",
        "b11b",
        "common",
        "memory",
        "bed21",
    )
]
rooms = [n for n in episodes if re.fullmatch("[abc][0-9]{2}", n)]
local = root / "local"
sd = next(local.glob("azahar-*/user/sdmc"))


def layer_patch(im, obj, pos, base=None):
    x, y = pos
    if base is None:
        base = blocks(im.tobytes())
    overlay = im.copy()
    overlay.alpha_composite(obj, (x, y))
    raw = blocks(overlay.tobytes())
    # Keep complete changed runs of 4x4 ETC blocks. The base is immutable.
    changed = np.frombuffer(raw, "<u8") != np.frombuffer(base, "<u8")
    edges = np.nonzero(np.diff(np.r_[False, changed, False]))[0].reshape(
        -1, 2
    )
    patch = bytearray()
    for a, b in edges:
        patch += struct.pack("<II", a, b - a) + raw[8 * a : 8 * b]
    return patch


def open_pc():
    fh = res.select_pc(root.parent / "ZETNG").open("rb")
    off, idx = res.bank.load_archive_voice_index(fh)

    def get(path):
        name = path.lower().encode("cp932")
        k = 0
        for c in name:
            k = (131 * k + (c & 223)) & 0x7FFFFFF
        k = 16 * k + (sum(name) & 15)
        if k in idx:
            ent = idx[k]
            fh.seek(off + ent[0])
            return res.crypt(fh.read(ent[2]), k)

    return get, fh, off, idx


def pack(kind, make):
    path = sd / f"native999-{kind}.bin"
    tmp = path.with_suffix(".partial")
    out = local / (kind + ".json")
    with tmp.open("wb") as stream:
        stream.write(bytes(16))
        crc = 0

        def put(b):
            nonlocal crc
            pos = stream.tell()
            stream.write(b)
            stream.write(bytes(-len(b) % 4))
            crc = zlib.crc32(b, crc)
            return pos

        result = make(put)
        size = stream.tell()
        tag = zlib.crc32(json.dumps(result, sort_keys=True).encode(), crc)
        stream.seek(0)
        stream.write(struct.pack("<4I", 0x3154534E, tag, size, crc))
        result.update(size=size, tag=tag)
        print(kind, size, tag, flush=True)
    tmp.replace(path)
    out.write_text(json.dumps(result, ensure_ascii=False), encoding="utf8")


def audio(put, language=None):
    import os
    language = language or os.environ.get("NATIVE999_VOICE", "jp")
    _, fh, off, idx = open_pc()
    bank = res.bank
    bank.SAMPLE_RATE = 32728
    mapping = res.meta("mapping")
    plan = res.meta("plan")
    clips = {}
    silence = np.zeros(round(bank.SAMPLE_RATE * 0.065), np.int16)
    for n in episodes:
        for i, ref in mapping.get("scr/" + n + ".fsb", {}).items():
            row = plan[int(ref[4:])]
            parts = [
                bank.resolve_archive_message((off, idx), m, language)
                for m in bank.alignment_message_ids(row)
            ]
            samples, _ = bank.compose_voice_pcm(fh, row, language, parts, silence)
            if len(samples):
                clips[n + ":" + i] = (put(samples.tobytes()), len(samples))
        print(n, len(clips), flush=True)
    fh.close()
    return {"clips": clips, "language": language}


def images(put):
    get, fh, off, idx = open_pc()
    meta = layouts(fh, off, idx, res.crypt)
    table, read, string = ds_table("pose", 8)
    backgrounds = set()
    sounds = set()
    poses = set()
    assets = {}
    layers = {}
    tracks = {}
    actors = {}
    missing = []
    for n in episodes:
        _, funcs, s, *_ = script(n)
        for fn, o in funcs:
            for i, (pos, b) in enumerate(o):
                if b[:2] != b"\r\xf4":
                    continue
                name = story.desc(b, s)
                if name == "?BG.Picture":
                    backgrounds.add(story.desc(o[i + 3][1], s)[1:])
                if name.startswith((":SE_", ":M")) and (
                    "_BGM_" in name or name.startswith(":SE_")
                ):
                    sounds.add(name)
                if name in ("?Chara.In", "?Chara.SlideXY") or name.startswith(
                    "?Call.CutIn_"
                ):
                    who, expr = [story.desc(o[i + j][1], s) for j in (2, 3)]
                    if expr.endswith(".0"):
                        poses.add((who, int(float(expr))))
    sounds.update(
        ":SE_B11D_PIANO_" + c for c in ["C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5"]
    )

    def image(path):
        raw = get(path + ".dds") or get(path + ".png")
        return Image.open(io.BytesIO(raw)).convert("RGBA") if raw else None

    for n in rooms:
        files = [
            story.d(f.encode("latin1"))[:-4]
            for f in rom.filenames.subfolder("bg/" + n).files
            if "#" not in f
        ]
        for view in sorted(
            f for f in files if "@" not in f and "&" not in f and "^" not in f
        ):
            path = "/bg/" + n + "/" + view
            im = image(path)
            if not im or im.size != (960, 544):
                missing.append(path)
                continue
            base = blocks(im.tobytes())
            assets[n + "/" + view] = put(base)
            for key in sorted(
                x for x in files if x.startswith((view + "@", view + "^"))
            ):
                key = key.replace("β備", "予備")
                p = "/bg/" + n + "/" + key
                obj = image(p)
                data = get(p + ".dat")
                if not obj or not data:
                    missing.append(p)
                    continue
                x, y, _, _ = struct.unpack_from(
                    "<4i", data, struct.unpack_from("<I", data, 4)[0]
                )
                patch = layer_patch(im, obj, (x, y), base)
                if patch:
                    layers[n + "/" + key] = (put(patch), len(patch))
        print(n, len(assets), len(layers), flush=True)
    for n, name in (("a12", "EVCG_01"), ("a21", "トルソー"), ("b21", "パソコン")):
        if n + "/" + name not in assets:
            assets[n + "/" + name] = assets[n + "/home_01"]
    for key in [
        "a11_trickingpicture/bg2_main",
        "a11_trickingpicture/bg_sub",
        "b11_piano/bg_piano",
        "a12_inputdevice/bg_nyuryoku",
    ]:
        folder, stem = key.split("/")
        im = image("/bg/minigame/" + folder + "/resource/" + stem)
        assets["*" + stem] = put(blocks(im.tobytes()))
    for name in sorted(backgrounds):
        path = "/bg/novel/" + pc_asset(name)
        im = image(path)
        if not im or im.width < 960 or im.height < 544:
            missing.append(path)
            continue
        assets[":" + name] = put(blocks(im.crop((0, 0, 960, 544)).tobytes()))
    print("scenes", len(assets), flush=True)
    atlas = {}
    for who, i in sorted(poses):
        try:
            title = string(read(table[who] + 4) + 12 * (i % 50)).decode("ascii")
            if title not in atlas:
                im = image("/cha/" + title)
                w, b, parts = actor_sheet(im, meta)
                atlas[title] = (w, put(b), len(b), parts)
            actors[who + ":" + str(i)] = atlas[title]
        except (
            AssertionError,
            KeyError,
            AttributeError,
            UnicodeError,
            IndexError,
            ValueError,
        ):
            missing.append(f"pose {who}/{i}")
    for name in sorted(sounds):
        raw = get("/sound/" + name[1:] + ".ogg")
        if raw:
            buf = track_pcm(raw)
            tracks[name] = (put(buf.tobytes()), len(buf))
        else:
            missing.append(name)
    fh.close()
    print(
        "actors",
        len(actors),
        "tracks",
        len(tracks),
        "unmatched",
        len(missing),
        missing[:10],
        flush=True,
    )
    return {
        "assets": assets,
        "layers": layers,
        "tracks": tracks,
        "actors": actors,
        "missing": missing,
    }


if __name__ == "__main__":
    import sys

    for kind, fn in (("world", images), ("speech", audio)):
        if len(sys.argv) == 1 or kind in sys.argv:
            pack(kind, fn)
