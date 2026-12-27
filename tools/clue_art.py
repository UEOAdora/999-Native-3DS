"""Import the player's ACG puzzle lettering without changing PC meshes or save IDs."""

import json
import struct

import numpy as np
from data import rom, script, story
from extra import parse_model
from world_assets import layer_patch, local

PHOTO = "タイタニック号の写真"
RED = "赤文字のメモ用紙"
BLUE = "青文字のメモ用紙"
MEMO = "メモ"
CABIN = (PHOTO, RED, BLUE)


def acg_model(name, pc):
    # These four edited B3D files in the supported ACG ROM were repacked as
    # literal AT5PX blocks. Never treat a compressed back-reference as pixels.
    path = ("item/" + name + ".b3d").encode("cp932").decode("latin1")
    src = bytes(rom.getFileByName(path))
    size = int.from_bytes(src[16:20], "little")
    if (
        src[:5] != b"AT5PX"
        or int.from_bytes(src[5:7], "little") != len(src)
        or size != len(pc)
        or size % 8
        or len(src) != 20 + size // 8 * 9
        or set(src[20::9]) != {255}
    ):
        raise ValueError(f"Unexpected ACG item format: {name}")
    raw = np.frombuffer(src, "u1", offset=20).reshape(-1, 9)[:, 1:].tobytes()
    translated, mesh, faces = parse_model(raw)
    original, pcmesh, pcfaces = parse_model(pc)
    if mesh != pcmesh or faces != pcfaces or translated == original:
        raise ValueError(f"ACG/PC item mismatch: {name}")
    return translated, pcmesh, pcfaces


def surface(texture):
    px = np.frombuffer(texture, "<u2").reshape(128, 128)
    return np.stack([px >> 11, (px >> 5) & 63, px & 31], axis=2) / np.array(
        [31, 63, 31]
    )


def paper(target, texture, corners, light):
    """Map the printed face onto the in-scene paper in native texture space.

    Corners are the origin, end of U and end of V in PC pixels. Use four
    samples on each axis to keep thin strokes readable on small tilted notes.
    """
    origin, right, bottom = np.asarray(corners, float)
    basis = np.array([right - origin, bottom - origin])
    quad = np.array([origin, right, bottom, right + bottom - origin])
    x0, y0 = quad.min(axis=0).astype(int)
    x1, y1 = np.ceil(quad.max(axis=0)).astype(int)
    assert 0 <= x0 < x1 <= target.shape[1] and 0 <= y0 < y1 <= target.shape[0]
    yy, xx = np.mgrid[y0:y1, x0:x1]
    grid = np.stack((xx, yy), axis=-1)
    inv = np.linalg.inv(basis)
    pixels = target[y0:y1, x0:x1, :3]
    total = np.zeros_like(pixels, dtype=float)
    for i in range(4):
        for j in range(4):
            u, v = np.moveaxis(
                (grid + [(i + 0.5) / 4, (j + 0.5) / 4] - origin) @ inv, 2, 0
            )
            inside = (u >= 0) & (u < 1) & (v >= 0) & (v < 1)
            tex = texture[
                np.clip((v * len(texture)).astype(int), 0, len(texture) - 1),
                np.clip((u * texture.shape[1]).astype(int), 0, texture.shape[1] - 1),
            ]
            total += np.where(inside[:, :, None], tex * light, pixels)
    pixels[:] = np.clip(np.rint(total / 16), 0, 255)
    return x0, y0, pixels.astype(np.uint16)


def packed(rgb):
    r, g, b = np.moveaxis(rgb, 2, 0)
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def add_clues(get, picture, put, table):
    # Keep the original ROM-indexed tables unchanged. A small compiled table
    # replaces only the relevant pixels, even when loading an older cabin save.
    entries = [story.d(k)[1:] for k in script("a01")[2] if k.startswith(b"^")]
    names = [
        line.split(" ", 1)[1]
        for line in (local / "tokens.txt").read_text(encoding="utf8").splitlines()
    ]
    tex = {
        name: acg_model(name, get("/item/" + name + ".b3d"))[0]
        for name in (*CABIN, MEMO)
    }
    pixels = []

    def store(data):
        pos = len(pixels)
        pixels.extend(data.ravel().tolist())
        return pos

    models = []
    icons = []
    for name in CABIN:
        index = entries.index(name)
        rgb565 = np.frombuffer(tex[name], "<u2")
        if name == PHOTO:
            # Increase contrast only on the printed reverse. The original
            # small, pale glyphs otherwise disappear under mesh lighting.
            rgb565 = rgb565.copy().reshape(128, 128)
            back = surface(tex[name])[64:126, :92] * 255
            shade = np.maximum(0, 207 - back.mean(axis=2, keepdims=True))
            rgb565[64:126, :92] = packed(
                np.clip(back - 1.4 * shade, 0, 255).astype(np.uint16)
            )
        models.append((index, store(rgb565)))
        if name == PHOTO:
            continue
        # The PC icon contains its own lettering, outside the model texture.
        image = np.array(picture("/item/" + name), dtype=np.uint16)
        assert image.shape == (80, 80, 4)
        paper(
            image,
            surface(tex[name])[:64],
            ((4, 49), (49, 4), (27, 72)),
            (224, 224, 221),
        )
        r, g, b, a = np.moveaxis(image, 2, 0)
        icons.append(
            (
                index,
                store(
                    ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 128)
                ),
            )
        )
    table("Choice", "clueModels", models)
    table("Choice", "clueIcons", icons)
    decals = []
    for key, ink, corners, light in [
        ("steerage_040_00", RED, ((178, 161), (214, 165), (178, 177)), (215, 206, 166)),
        ("steerage_060_00", RED, ((426, 74), (489, 74), (426, 105)), (198, 187, 147)),
        ("home_01@" + RED, RED, ((18, 17), (54, 21), (18, 33)), (130, 123, 97)),
        ("洗面台付近@" + RED, RED, ((26, 26), (89, 26), (26, 57)), (135, 125, 96)),
        (
            "ベッド１@枕、メモ有り",
            BLUE,
            ((159, 103), (229, 95), (165, 117)),
            (66, 64, 54),
        ),
    ]:
        if "@" in key:
            base, obj = key.split("@")
            scene, layer = names.index("@" + base), names.index("@" + obj)
            path = "/bg/a01/" + key
            info = get(path + ".dat")
            x, y = struct.unpack_from("<ii", info, struct.unpack_from("<I", info, 4)[0])
        else:
            scene, layer = names.index(":" + key), -1
            path = "/bg/novel/" + key
            x = y = 0
        im = np.array(picture(path))
        u, v, rgb = paper(im, surface(tex[ink])[:64], corners, light)
        h, w = rgb.shape[:2]
        decals.append((scene, layer, x + u, y + v, w, h, store(packed(rgb))))
    table("ClueDecal", "clueDecals", decals)
    table(
        "unsigned short",
        "cluePixels",
        [",".join(map(str, pixels[i : i + 24])) for i in range(0, len(pixels), 24)],
    )
    # The later room uses compressed ETC layers. Repack just the two visible
    # variants; resolve by their original bank positions to preserve saves.
    world = json.loads((local / "world.json").read_text(encoding="utf8"))
    patches = []
    for key, corners in [
        ("c31/h06_机_引き出し@メモ", ((12, 68), (138, 3), (35, 112))),
        ("c31/h06_机■開いた@メモ", ((17, 27), (89, 10), (26, 51))),
    ]:
        src = "/bg/" + key
        obj = picture(src)
        rgba = np.array(obj)
        paper(rgba, surface(tex[MEMO])[:56], corners, (54, 49, 45))
        obj.frombytes(rgba.tobytes())
        info = get(src + ".dat")
        pos = struct.unpack_from("<ii", info, struct.unpack_from("<I", info, 4)[0])
        base = picture(src.split("@")[0])
        patch = layer_patch(base, obj, pos)
        patches.append((0x40000000 + world["layers"][key][0], put(patch), len(patch)))
    table("ClueLayer", "clueLayers", patches)
    print(
        "ACG clue art:",
        len(models) + 1,
        "textures,",
        len(icons),
        "icons,",
        len(decals) + len(patches),
        "scene variants",
    )
