"""Build camera tiles and flashback textures while keeping the original save IDs."""

import json
from math import ceil

from cinema import blocks
from data import script, story
from stairs import pc_asset
from world_assets import episodes, local


def scripted_images():
    moving = set()
    monochrome = set()
    wipe = set()
    for ep in episodes:
        _, funcs, strings, *_ = script(ep)
        for _, seq in funcs:
            frame = None
            mono = False
            for i, (_, op) in enumerate(seq):
                if op[:2] != b"\r\xf4":
                    continue
                name = story.desc(op, strings)
                if name in ("?BG.Picture", "?BG.Wipe"):
                    if story.desc(seq[i + 2][1], strings) == "1.0":
                        continue
                    frame = story.desc(seq[i + 3][1], strings)
                    if name == "?BG.Wipe":
                        wipe.add(frame)
                elif name == "?BG.Slide":
                    assert frame
                    moving.add(frame)
                elif name == "?View.MonoIn":
                    mono = True
                elif name == "?View.MonoOut":
                    mono = False
                if mono and frame:
                    monochrome.add(frame)
    return moving, monochrome, wipe


def add_sequences(tokens, picture, put, table):
    assets = json.loads((local / "world.json").read_text(encoding="utf8"))["assets"]
    moving, mono, wipe = scripted_images()
    rows = []
    wipes = []
    for key in sorted(moving | mono | wipe):
        name = key[1:].lstrip("#")
        asset = key
        if "/" in name:
            folder, leaf = name.split("/", 1)
            asset = folder.lower() + "/" + leaf
            path = "/bg/" + asset
        else:
            path = "/bg/novel/" + pc_asset(name)
        im = picture(path)
        if key in wipe:
            assert im.size == (960, 544)
            wipes.append((tokens.index(key), 0x74000000 + put(blocks(im.tobytes()))))
            continue
        # Each texture tile stays at source resolution. An overlap prevents
        # any padded pixels from leaking through the bilinear filter at seams.
        nx = ceil((im.width - 2) / 958)
        ny = ceil((im.height - 2) / 542)
        assert nx * ny <= 4 and im.width >= 960 and im.height >= 544

        def encode(source, nx=nx, ny=ny):
            chunks = []
            for row in range(ny):
                for col in range(nx):
                    x = min(col * 958, source.width - 960)
                    y = min(row * 542, source.height - 544)
                    chunks.append(
                        blocks(source.crop((x, y, x + 960, y + 544)).tobytes())
                    )
            return put(b"".join(chunks))

        color = encode(im) if key in moving else 0
        gray = encode(im.convert("L").convert("RGBA")) if key in mono else 0
        assert color or im.size == (960, 544)
        rows.append(
            (0x50000000 + assets[asset], color, gray, im.width, im.height, nx, ny)
        )
    table("CameraImage", "cameraImages", sorted(rows))
    table("Choice", "wipeScenes", wipes)
    print(
        "Campaign backgrounds",
        len(moving),
        "pans",
        len(mono),
        "flashback sources",
        len(wipes),
        "wipes",
    )
