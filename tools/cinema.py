"""Build an optional local SD cache from the same PC movies and DS opening."""

import struct
import subprocess
import sys
from pathlib import Path

import numpy as np

root = Path(__file__).resolve().parents[1]
local = root / "local"
sys.path.insert(0, str(local / "pylib"))
import etcpak


def blocks(frame):
    # ETC1 uses 4x4 blocks. PICA orders them inside 8x8 tiles and reads each block little endian.
    raw = etcpak.compress_etc1_rgb(frame, 960, 544)
    source = np.frombuffer(raw, ">u8").reshape(68, 2, 120, 2)
    tiles = np.zeros((68, 128, 2, 2), "<u8")
    tiles[:, :120] = source.transpose(0, 2, 1, 3)
    return tiles.tobytes()


# The cache order matches films[] followed by hallFilms[].
MOVIES = [
    "tpproom_water_010",
    "seekawayout_010",
    "tpproom_exit_010",
    "youfoundit_010",
    "bigstairB_exit_040",
    "bigstairB_exit_020",
    "bigstairB_exit_021",
    "common_red_040",
    "bigstairB_exit_010",
    "passageB_exit_011",
    "common_dead_040",
    "passageB_exit_021",
    "common_dead_030",
    "passageB_exit_031",
]
FRAME_COUNTS = [122, 232, 116, 202, 57, 97, 123, 57, 97, 128, 57, 128, 57, 108]
HEADER_BYTES = 1024


def motion():
    import countdown

    path = local / "reference/ship.rgb565"
    if not path.is_file():
        subprocess.run(
            [sys.executable, str(root / "tools/reference.py"), "--motion"], check=True
        )
    src = np.memmap(path, "<u2", "r").reshape(-1, 1 + 256 * 384)
    ticks = src[:, 0].astype(int)
    assert (
        len(ticks) == 319
        and ticks[0] == 0
        and ticks[-1] < 1700
        and np.all(np.diff(ticks) > 0)
    )
    # Redraw even when only the clock overlay changes. Keep every real ship update.
    clock = 4 * (countdown.START + countdown.STEP * np.arange(10))
    timeline = np.union1d(ticks, clock)
    indices = np.searchsorted(ticks, timeline, side="right") - 1
    return timeline, opening(src, indices)


def opening(src, indices):
    y, x = np.mgrid[:384, :256]
    index = (
        (y & ~7) * 256
        + (x & ~7) * 8
        + (x & 1)
        + 2 * (y & 1)
        + 2 * (x & 2)
        + 4 * (y & 2)
        + 4 * (x & 4)
        + 8 * (y & 4)
    )
    tiles = np.empty(256 * 384, "<u2")
    for j in indices:
        tiles[index.ravel()] = src[j, 1:]
        yield tiles.tobytes()


def pc(name, *, native=False):
    cmd = [
        "ffmpeg",
        "-v",
        "error",
        "-i",
        str(local / (name + ".avi")),
        # Only the versioned story packs retain their original compact fallback.
        # AVI pts jumps from 0 to 0.100. Retain the leading two hold slots.
        "-vf",
        "fps=30" if native else "fps=15",
        "-pix_fmt",
        "rgba",
        "-f",
        "rawvideo",
        "-",
    ]
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as p:
        while frame := p.stdout.read(960 * 544 * 4):
            assert len(frame) == 960 * 544 * 4
            yield blocks(frame)
        if p.wait():
            raise ValueError(name)


def hd_ship():
    """Keep the PC ship shots at 960x544, on the lower DS timeline.
    Trim out the PC-only cuts to red digits and static. Dodge cross-cut
    blending by decoding each shot independently, then dissolve the joins.
    """
    from PIL import Image

    src = local / "opening_ship_020.avi"
    size = (960, 544)
    black = Image.new("RGBA", size, "black")
    white = Image.new("RGBA", size, "white")

    def decode():
        cmd = [
            "ffmpeg",
            "-v",
            "error",
            "-i",
            str(src),
            "-vf",
            "fps=30",
            "-pix_fmt",
            "rgba",
            "-f",
            "rawvideo",
            "-",
        ]
        with subprocess.Popen(cmd, stdout=subprocess.PIPE) as p:
            while b := p.stdout.read(960 * 544 * 4):
                yield Image.frombytes("RGBA", size, b)
            assert p.wait() == 0

    source = enumerate(decode())

    def segment(first, last, n):
        # Re-time only the long pans. In the funnel shot each output frame
        # comes directly from the next PC frame without blending.
        current = None
        pos = -1
        for k in range(n):
            base, frac = divmod(k * (last - first), n - 1)
            while pos < first + base + bool(frac):
                old = current
                pos, current = next(source)
            yield Image.blend(old, current, frac / (n - 1)) if frac else current

    def join(left, right, n):
        from collections import deque

        tail = deque()
        for frame in left:
            tail.append(frame)
            if len(tail) > n:
                yield tail.popleft()
        for i, frame in enumerate(tail):
            yield Image.blend(frame, next(right), (i + 1) / (n + 1))
        yield from right

    start = blocks(black.tobytes())
    for i in range(81):
        yield start
    hull = segment(0, 245, 297)
    funnel = segment(382, 547, 166)
    bow = segment(660, 888, 309)
    for j, frame in enumerate(join(join(hull, funnel, 18), bow, 9)):
        if j < 28:
            frame = Image.blend(black, frame, (j + 1) / 28)
        yield blocks(frame.tobytes())
    for frame in segment(1022, 1035, 14):
        yield blocks(frame.tobytes())
    for _ in source:
        pass
    end = blocks(white.tobytes())
    for i in range(10):
        yield end


def build(target):
    ds_mode = "--nds" in sys.argv
    ticks, intro = motion() if ds_mode else (np.array([], dtype="<u2"), hd_ship())
    files = [intro] + [pc(name, native=True) for name in MOVIES]
    temp = target.with_suffix(".partial")
    with temp.open("wb") as out:
        out.write(bytes(HEADER_BYTES))
        values = [0x324D564E if ds_mode else 0x334D564E, 30]
        for i, frames in enumerate(files):
            start = out.tell()
            count = 0
            for frame in frames:
                out.write(frame)
                count += 1
            values.extend([start, count])
            print("SD film", i, count, "frames", flush=True)
        assert values[3::2] == [len(ticks) if ds_mode else 850] + FRAME_COUNTS, values
        out.seek(0)
        out.write(struct.pack("<32I", *values))
        out.write(ticks.astype("<u2").tobytes())
        assert out.tell() <= HEADER_BYTES
    temp.replace(target)


if __name__ == "__main__":
    build(next(local.glob("azahar-*/user/sdmc")) / "native999-a01-video.bin")
