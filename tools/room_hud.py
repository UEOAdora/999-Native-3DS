"""Rebuild the investigation HUD from local DS OBJ captures and item tiles."""

import json
import struct

import numpy as np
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


def scale(layer):
    # Premultiplied resampling prevents black fringes at transparent edges.
    rgb = np.stack([((layer >> s) & 31) for s in (0, 5, 10)], axis=-1)
    rgba = np.empty((*layer.shape, 4), "u1")
    rgba[..., :3] = (rgb << 3) | (rgb >> 2)
    rgba[..., 3] = (layer != 0) * 255
    h, w = layer.shape
    im = Image.fromarray(rgba).resize((round(w * 1.25), round(h * 1.25)), Image.Resampling.LANCZOS)
    r, g, b, a = (np.asarray(im, dtype=np.uint16) >> 4).transpose(2, 0, 1)
    return ((r << 12) | (g << 8) | (b << 4) | a).astype("<u2")


def build():
    empty, held, book = (sprites(n) for n in (2, 4, 37))
    first = [story.d(t) for t in script("a01")[2] if t.startswith(b"^")]
    assert len(first) == 9
    held[164:188, 4:28] = item("^フォトフレーム")
    for step, layer in [(2, empty), (4, held), (37, book)]:
        verify(step, layer)
    data = bytearray()
    header = []

    def put(name, pixels):
        assert pixels.any(), name
        out = scale(pixels)
        header.append(f"#define HUD_{name} {len(data)//2}, {out.shape[1]}, {out.shape[0]}")
        data.extend(out.tobytes())

    put("ITEM_OFF", empty[4:20, 4:60])
    put("ITEM", held[4:20, 4:60])
    put("FILE_OFF", empty[4:20, 200:256])
    put("FILE", book[4:20, 200:256])
    put("MAP", empty[174:190, 211:251])
    put("LEFT", empty[74:122, 4:20])
    put("RIGHT", empty[74:122, 240:256])
    put("BACK", held[176:192, 106:154])
    db = json.loads((local / "campaign.json").read_text(encoding="utf8"))
    names = first + [db["tokens"][i[1]] for i in db["items"]]
    header.append(f"#define HUD_ITEMS {len(data)//2}")
    header.append(f"#define HUD_COUNT {len(names)}")
    for name in names:
        data.extend(scale(item(name)).tobytes())
    (local / "room-hud.bin").write_bytes(data)
    (local / "room_hud.h").write_text("\n".join(header) + "\n", encoding="ascii")
    print("Verified DS room HUD and", len(names), "item slots")


if __name__ == "__main__":
    build()
