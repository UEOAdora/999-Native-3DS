import io, struct
import numpy as np
from PIL import Image


def xy(b, i):
    v = b[i]
    i += 1
    if v != 255:
        return v & 15, v >> 4, i
    if b[i] != 255:
        return b[i], b[i + 1], i + 2
    return *struct.unpack_from("<2H", b, i + 1), i + 5


def shapes(b):
    if not b:
        return
    u = lambda p: struct.unpack_from("<I", b, p)[0]
    q = u(u(4) + 24)
    if not q:
        return
    for j in range(q + 4, q + 4 + 16 * u(q), 16):
        k = u(j + 8)
        name = b[u(j) :].split(b"\0")[0].decode("cp932")
        i = k + 4
        for _ in range(u(k) // 2):
            if b[i] != 1:
                break
            assert b[i] == 1, (name, i, b[i : i + 12])
            x, y, i = xy(b, i + 2)
            i = (i + 3) & ~3
            assert b[i] == 2
            n = int.from_bytes(b[i + 2 : i + 4], "little")
            i += 4
            arr = []
            for z in range(n):
                a, c, i = xy(b, i)
                arr.append((a, c))
            i = (i + 3) & ~3
            # Signed variable-length deltas encode cubic control points in DS units.
            v = np.array(arr)
            v = np.where(v % 2, -v - 1, v)
            # Some PC outlines are open. The hit tester closes the last
            # segment back to the first vertex.
            assert len(v) % 3 == 0
            nodes = np.vstack(([x, y], v.cumsum(0) + [x, y]))
            path = []
            for z in range(0, len(v), 3):
                a1, b1, c1, d1 = nodes[z : z + 4]
                for t in [0, 0.25, 0.5, 0.75]:
                    path.append(
                        (1 - t) ** 3 * a1
                        + 3 * t * (1 - t) ** 2 * b1
                        + 3 * t * t * (1 - t) * c1
                        + t**3 * d1
                    )
            yield (
                name,
                np.unique(
                    np.rint(np.array(path) * [320 / 512, 240 / 384]).astype(int),
                    axis=0,
                    return_index=True,
                )[1],
                path,
            )


def build_room(
    resource, rom, actions, tokens, overlays, emit, array, blob, picture, item_names
):
    from data import story

    coords = []
    hits = []
    for file in rom.filenames.subfolder("bg/a01").files:
        key = story.d(file.encode("latin1"))[:-4]
        view, _, layer = key.partition("@")
        base = "@" + view.split("■")[0]
        if base not in tokens or "@" + view not in tokens:
            continue
        scene = tokens.index(base)
        v = tokens.index("@" + view)
        oid = next(
            (
                i
                for i, x in enumerate(overlays)
                if x[0] == v and tokens[x[1]] == "@" + layer
            ),
            -1,
        )
        if layer and oid == -1:
            continue
        for name, unique, path in shapes(resource("/bg/a01/" + key + ".dat")):
            fn = next((j for t, j, a in actions if t == scene and a == name), 0)
            if not fn:
                continue
            points = np.rint(np.array(path) * [320 / 512, 240 / 384]).astype(int)[
                sorted(unique)
            ]
            if len(points) < 3:
                continue
            hits.append((v, oid, fn, len(coords), len(points)))
            coords.extend(points)
    array("Point", "points", coords)
    array("Hit", "hits", hits)
    print(
        "PC paths",
        len(hits),
        "unmapped",
        [
            (j, a)
            for t, j, a in actions
            if a not in ("左", "右", "下") and j not in {h[2] for h in hits}
        ],
    )
    sprites = []
    for group, keys in [
        ("room", "esclape_left esclape_right esclape_down l_item r_file menu"),
        (
            "a01_suitcase",
            "icon_redkey_tate icon_bluekey_tate icon_reset icon_quit "
            + " ".join("icon_trankdial_" + str(i) for i in range(10)),
        ),
        ("a01_cardlock", "card1 card2 card3 card6 card7 card8 device_on asterisk"),
        (
            "a01_cardlock",
            "card1off card2off card3off card6off card7off card8off device_off",
        ),
        ("a01_suitcase", "icon_redkey_yoko icon_bluekey_yoko"),
        ("inventory", " ".join(item_names)),
    ]:
        for key in keys.split():
            im = Image.open(
                io.BytesIO(
                    resource("/item/" + key + ".png")
                    if group == "inventory"
                    else resource("/bg/minigame/" + group + "/resource/" + key + ".png")
                )
            ).convert("RGBA")
            r, g, b, a = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
            rgb = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 128)
            sprites.append((*im.size, blob(rgb.astype("<u2").tobytes())))
    x = y = h = 0
    for w, ht, _ in sorted(sprites, key=lambda sprite: -sprite[1]):
        if x + w > 1024:
            x, y, h = 0, y + h + 2, 0
        x += w + 2
        h = max(h, ht)
    assert y + h <= 1024
    array("Sprite", "sprites", sprites)
    for k, path in [
        ("RED_BG", "a01_suitcase/bg_trank_red"),
        ("BLUE_BG", "a01_suitcase/bg_trank_blue"),
        ("CARD_BG", "a01_cardlock/bg_cardlock"),
    ]:
        a, b = path.split("/")
        emit("#define " + k + " " + str(picture("minigame/" + a + "/resource/" + b)))
    frame = rom.getFileByName("etc/frame.dat")
    emit("#define DS_FRAME " + str(blob(frame[16:272])))
    pal = (
        np.frombuffer(frame[1168:1232], dtype=np.uint8).reshape(16, 4).astype(np.uint16)
    )
    emit(
        "static const unsigned short framePal[]={"
        + ",".join(
            map(
                str,
                ((pal[:, 0] >> 3) << 11) | ((pal[:, 1] >> 2) << 5) | (pal[:, 2] >> 3),
            )
        )
        + "};"
    )
