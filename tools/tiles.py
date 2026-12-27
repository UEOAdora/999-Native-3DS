"""Prepare PICA tile ordering without changing scene offsets or colour values."""

import numpy as np

WIDTH, HEIGHT = 960, 544
BLOCKS = WIDTH * HEIGHT // 16


def morton_order(side):
    # Original row-major index of each pixel in a PICA tile.
    y, x = np.indices((side, side))
    code = (x & 1) + 2 * (y & 1) + 2 * (x & 2) + 4 * (y & 2) + 4 * (x & 4) + 8 * (y & 4)
    return np.argsort(code.ravel())


def tiles(pixels, side):
    h, w = pixels.shape[:2]
    return (
        pixels.reshape(h // side, side, w // side, side)
        .transpose(0, 2, 1, 3)
        .reshape(-1, side * side)[:, morton_order(side)]
    )


def palette(endpoints):
    # Match the original renderer's integer interpolation, including the
    # three-colour case. DXT1 palettes are shared across all the cabin views.
    a, b = endpoints & 65535, endpoints >> 16
    opaque = a > b

    def blend(x, y):
        result = 0
        for shift, mask in ((11, 31), (5, 63), (0, 31)):
            left, right = (a >> shift) & mask, (b >> shift) & mask
            result |= ((left * x + right * y) // (x + y)) << shift
        return result

    return np.stack(
        (
            a,
            b,
            blend(opaque.astype(np.uint32) + 1, 1),
            np.where(opaque, blend(1, 2), 0),
        ),
        axis=1,
    ).astype("<u2")


def selectors(words):
    result = np.zeros_like(words)
    for n, j in enumerate(morton_order(4)):
        result |= ((words >> int(2 * j)) & 3) << (2 * n)
    return result


def prepare(data, addresses, layers, blob):
    # All transforms happen after calculating the original save compatibility
    # tag. Data already referenced by a saved scene retains its size and ID.
    packed = []
    for offset in sorted(set(addresses)):
        kind = data[offset : offset + 4]
        if kind == b"RGB5":
            end = offset + 4 + WIDTH * HEIGHT * 2
            src = np.frombuffer(data[offset + 4 : end], "<u2").reshape(HEIGHT, WIDTH)
            data[offset:end] = b"TIL5" + tiles(src, 8).tobytes()
        elif kind == b"DXT1":
            packed.append(offset)
        else:
            raise ValueError(f"Unknown scene at {offset}")
    blocks = np.stack(
        [
            np.frombuffer(data[pos + 4 : pos + 4 + 8 * BLOCKS], "<u4").reshape(
                BLOCKS, 2
            )
            for pos in packed
        ]
    )
    endpoints, ids = np.unique(blocks[:, :, 0], return_inverse=True)
    table = blob(palette(endpoints).tobytes())
    blocks[:, :, 0] = table + 8 * ids.reshape(-1, BLOCKS)
    blocks[:, :, 1] = selectors(blocks[:, :, 1])
    for pos, image in zip(packed, blocks, strict=True):
        # Each 8x8 tile contains four consecutive 4x4 blocks.
        tiled = image.reshape(HEIGHT // 8, 2, WIDTH // 8, 2, 2).transpose(0, 2, 1, 3, 4)
        data[pos : pos + 4 + 8 * BLOCKS] = b"PAL4" + tiled.tobytes()
    for _, _, x, y, w, h, pos in layers:
        assert all(v % 8 == 0 for v in [x, y, w, h])
        assert 0 <= x <= WIDTH - w and 0 <= y <= HEIGHT - h
        end = pos + w * h * 2
        data[pos:end] = tiles(
            np.frombuffer(data[pos:end], "<u2").reshape(h, w), 8
        ).tobytes()
    print(
        "Tiled",
        len(set(addresses)),
        "scenes and",
        len(layers),
        "overlays using",
        len(endpoints),
        "palettes",
    )
