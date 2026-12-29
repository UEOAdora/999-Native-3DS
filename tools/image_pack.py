"""Pack a standalone Azahar homebrew image from the user's local imports."""

import argparse
import hashlib
import json
import os
import shutil
import struct
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
local = root / "local"
sys.path.insert(0, str(local / "pylib"))
import lz4.block as lz
import numpy as np
from tiles import tiles

frame = 1024 * 544 // 2
names = "stairs m10a a11b b11b world speech cinematics exhibits a01-video media".split()
cache = local / "standalone.romfs"
pinned = os.environ.get("NATIVE999_PINNED") == "1"
if pinned:
    cache = local / "release-art/base.romfs"
idx = cache.with_suffix(".stamp")
start = 4096


def rom_header(length):
    # Level 3 RomFS, one contiguous file to keep video seeks cheap.
    null = 0xFFFFFFFF
    name = "content.bin".encode("utf-16le")
    data = bytearray(start)
    struct.pack_into(
        "<10I", data, 0, 40, 40, 4, 44, 24, 68, 4, 72, 32 + len(name) + 2, start
    )
    struct.pack_into("<I6II", data, 40, 0, 0, null, null, 0, null, 0, 0)
    struct.pack_into("<IIQQII", data, 72, 0, null, 0, length - start, null, len(name))
    data[104 : 104 + len(name)] = name
    return data


def source_path(sd, name):
    return local / "media.bin" if name == "media" else sd / f"native999-{name}.bin"


def build():
    if pinned:
        return
    sd = next(local.glob("azahar-*/user/sdmc"))
    sources = [source_path(sd, n) for n in names]
    meta = local / "cinematics.json"
    state = [
        [f.name, f.stat().st_size, f.stat().st_mtime_ns]
        for f in [Path(__file__), meta, *sources]
    ]
    if (
        cache.is_file()
        and idx.is_file()
        and json.loads(idx.read_text()) == [state, cache.stat().st_size]
    ):
        return
    cut = min(r[0] for r in json.loads(meta.read_text())["clips"].values())
    tmp = cache.with_suffix(".partial")
    entries = []
    with tmp.open("wb") as out:
        out.write(bytes(start * 2))
        for i, path in enumerate(sources):
            length = path.stat().st_size
            raw = {6: cut, 8: 1024}.get(i, length)
            count, extra = divmod(length - raw, frame)
            assert not extra
            out.write(bytes(-out.tell() % 4096))
            offset = out.tell()
            with path.open("rb") as src:
                remaining = raw
                while remaining:
                    b = src.read(min(remaining, 8 << 20))
                    if not b:
                        raise EOFError(path)
                    remaining -= len(b)
                    out.write(b)
                table = 0
                if count:
                    positions = []
                    for _ in range(count):
                        data = src.read(frame)
                        assert len(data) == frame
                        coded = lz.compress(
                            data,
                            mode="high_compression",
                            compression=4,
                            store_size=False,
                        )
                        if len(coded) >= frame:
                            coded = data
                        positions.append(out.tell())
                        out.write(coded)
                    positions.append(out.tell())
                    table = out.tell()
                    out.write(struct.pack(f"<{count + 1}I", *positions))
                assert not src.read(1)
            print(names[i], length, "->", out.tell() - offset, flush=True)
            entries.append((offset, length, raw, table, count))
        length = out.tell()
        assert length + 80 * 1024**2 < 2**32
        out.seek(0)
        out.write(rom_header(length))
        out.write(struct.pack("<4I", 0x3953464E, 1, length, len(entries)))
        for row in entries:
            out.write(struct.pack("<5I", *row))
    tmp.replace(cache)
    idx.write_text(json.dumps([state, length]))


def smdh():
    if pinned:
        return (local / "release-art/icon.icn").read_bytes()
    from legacy_pack import hd, master, LZ
    from legacy_art import pack
    suffix = "（英配）" if os.environ.get("NATIVE999_VOICE") == "en" else ""
    icon = bytearray(0x36C0)
    icon[:4] = b"SMDH"
    for i in range(16):
        for offset, t in [
            (0, "999  极限脱出" + suffix),
            (0x80, "极限脱出  9小时 9人 9扇门" + suffix),
            (0x180, "Nonary • 3DS"),
        ]:
            raw = t.encode("utf-16le")
            k = 8 + i * 0x200 + offset
            icon[k : k + len(raw)] = raw
    struct.pack_into("<I", icon, 0x2018, 0x7FFFFFFF)
    struct.pack_into("<I", icon, 0x2028, 1)
    # NDS banner icon from the same local cartridge as the title.
    from data import rom

    banner = rom.iconBanner
    palette = np.frombuffer(banner, "<u2", 16, 0x220)
    packed = np.frombuffer(banner, "u1", 512, 0x20)
    t = np.stack((packed & 15, packed >> 4), axis=1).reshape(4, 4, 8, 8)
    bgr = palette[t.transpose(0, 2, 1, 3).reshape(32, 32)]
    pixels = (((bgr & 31) << 11) | ((bgr & 992) << 1) | ((bgr >> 10) & 31)).astype(
        "<u2"
    )
    k = 0x2040
    for side in (24, 48):
        p = np.arange(side) * 32 // side
        scaled = (pack(master("launcher").resize((side,side),LZ))
                  if hd else pixels[p[:, None], p])
        raw = tiles(scaled, 8).tobytes()
        icon[k : k + len(raw)] = raw
        k += len(raw)
    return icon


def write_volume(out):
    # Keep all ten original banks at their original offsets. Only the outer
    # RomFS file length grows. The cached volume is never modified.
    demo = local / "title-demo.bin"
    size_line = f"#define DEMO_SIZE {demo.stat().st_size}u"
    if size_line not in (local / "title_demo.h").read_text("ascii").splitlines():
        raise ValueError("Rebuild title-demo.bin and title_demo.h together")
    total = cache.stat().st_size + demo.stat().st_size
    if total >= 2**32:
        raise ValueError("Volume too large")
    with cache.open("rb") as f, demo.open("rb") as movie:
        out.write(rom_header(total))
        f.seek(start)
        shutil.copyfileobj(f, out, 8 << 20)
        shutil.copyfileobj(movie, out, 8 << 20)


def package(exe, target):
    data = exe.read_bytes()
    assert data[:6] == b"3DSX\x20\x00"
    icon = smdh()
    sid = len(data) + 12
    off = (sid + len(icon) + 4095) & ~4095
    assert off + cache.stat().st_size + (local / "title-demo.bin").stat().st_size < 2**32
    tmp = target.with_suffix(".partial")
    with tmp.open("wb") as out:
        out.write(
            data[:4]
            + b"\x2c\x00"
            + data[6:32]
            + struct.pack("<3I", sid, len(icon), off)
            + data[32:]
        )
        out.write(icon)
        out.write(bytes(off - out.tell()))
        write_volume(out)
    tmp.replace(target)
    print(target, target.stat().st_size, flush=True)


def verify(target):
    sd = next(local.glob("azahar-*/user/sdmc"))
    with target.open("rb") as f:
        f.seek(40)
        (fs,) = struct.unpack("<I", f.read(4))
        f.seek(fs + start)
        magic, version, total, amount = struct.unpack("<4I", f.read(16))
        assert (magic, version, total, amount) == (
            0x3953464E,
            1,
            target.stat().st_size - fs - (local / "title-demo.bin").stat().st_size,
            len(names),
        )
        entries = list(struct.iter_unpack("<5I", f.read(20 * amount)))
        f.seek(fs + total)
        assert f.read() == (local / "title-demo.bin").read_bytes()
        if pinned:
            with cache.open("rb") as source:
                source.seek(start)
                f.seek(fs + start)
                while block := source.read(8 << 20):
                    if f.read(len(block)) != block:
                        raise IOError("Pinned volume mismatch")
            print("verified pinned banks and title demo")
            return
        for n, (offset, length, raw, table, count) in zip(names, entries):
            with (source_path(sd, n)).open("rb") as source:
                f.seek(fs + offset)
                remaining = raw
                while remaining:
                    size = min(remaining, 8 << 20)
                    block = f.read(size)
                    if len(block) != size or block != source.read(size):
                        raise IOError(n)
                    remaining -= size
                if count:
                    f.seek(fs + table)
                    positions = struct.unpack(f"<{count + 1}I", f.read(4 * (count + 1)))
                    assert positions[0] == offset + raw and positions[-1] == table
                    f.seek(fs + positions[0])
                    for a, b in zip(positions, positions[1:]):
                        assert 0 < b - a <= frame
                        data = f.read(b - a)
                        if len(data) < frame:
                            data = lz.decompress(data, uncompressed_size=frame)
                        if len(data) != frame or data != source.read(frame):
                            raise IOError((n, a))
                assert source.tell() == length and not source.read(1)
            print("verified", n, length, count, flush=True)
    with target.open("rb") as f:
        print("SHA256", hashlib.file_digest(f, "sha256").hexdigest())


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--verify", type=Path)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    if args.verify:
        verify(args.verify)
    else:
        build()
        if args.output:
            package(local / "999.3dsx", args.output)
