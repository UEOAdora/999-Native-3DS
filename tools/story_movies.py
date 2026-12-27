"""Build a local, seekable 30 fps movie bank for the DS campaign."""

import json
import struct
import subprocess
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

from cinema import MOVIES, blocks
from world_assets import episodes, local, open_pc, script, sd, story


def movie_ids():
    result = {}
    for n in episodes:
        _, funcs, strings, *_ = script(n)
        for fn, seq in funcs:
            for i, (pos, b) in enumerate(seq):
                if b[:2] != b"\r\xf4":
                    continue
                command = story.desc(b, strings)
                if command.startswith("?System.PlayMovie"):
                    name = story.desc(seq[i + 2][1], strings)[1:]
                    result[name] = result.get(name, 0) | (
                        2 if command.endswith("Sub") else 1
                    )
    return dict(sorted(result.items()))


def encode(path):
    args = ["ffmpeg", "-nostdin", "-v", "error", "-threads", "2", "-i", str(path)]
    pcm = subprocess.run(
        args + ["-vn", "-ac", "1", "-ar", "24000", "-f", "s16le", "pipe:1"],
        check=False,
        capture_output=True,
    )
    if pcm.returncode and b"does not contain any stream" not in pcm.stderr:
        raise ValueError((path, pcm.stderr))
    target = path.with_suffix(".etc")
    with (
        target.open("wb") as out,
        subprocess.Popen(
            args
            + ["-an", "-vf", "fps=30", "-pix_fmt", "rgba", "-f", "rawvideo", "pipe:1"],
            stdout=subprocess.PIPE,
        ) as proc,
    ):
        count = 0
        while frame := proc.stdout.read(960 * 544 * 4):
            assert len(frame) == 960 * 544 * 4
            out.write(blocks(frame))
            count += 1
        if proc.wait() or not count:
            raise ValueError(path)
    return pcm.stdout, count, target


def build():
    names = movie_ids()
    get, fh, _, _ = open_pc()
    path = sd / "native999-cinematics.bin"
    tmp = path.with_suffix(".partial")
    data = {}
    with (
        TemporaryDirectory(dir=local) as temp,
        tmp.open("wb") as f,
        ThreadPoolExecutor(3) as pool,
    ):
        pending = {}
        for n in names:
            if n.lower() in {x.lower() for x in MOVIES}:
                continue
            src = get("/movie/" + n + ".avi")
            if not src or src[:4] != b"RIFF":
                raise ValueError(n)
            p = Path(temp) / (n + ".avi")
            p.write_bytes(src)
            pending[n] = pool.submit(encode, p)
        fh.close()
        f.write(bytes(16))
        frames = {}
        for n, task in pending.items():
            pcm, count, target = task.result()
            frames[n] = (count, target)
            data[n] = [0, count, f.tell(), len(pcm) // 2]
            f.write(pcm)
            f.write(bytes(-len(pcm) % 4))
            print(
                n,
                count,
                len(pcm) // 2,
                round((len(pcm) // 2 - count * 800) / 24),
                flush=True,
            )
        crc = 0
        for n, (count, target) in frames.items():
            data[n][0] = f.tell()
            with target.open("rb") as stream:
                while raw := stream.read(2**20):
                    crc = zlib.crc32(raw, crc)
                    f.write(raw)
            assert f.tell() - data[n][0] == count * (1024 * 544 // 2)
        size = f.tell()
        assert size < 2**32
        tag = zlib.crc32(json.dumps(data, sort_keys=True).encode(), crc)
        f.seek(0)
        f.write(struct.pack("<4I", 0x3154534E, tag, size, crc))
    tmp.replace(path)
    (local / "cinematics.json").write_text(
        json.dumps({"size": size, "tag": tag, "clips": data, "targets": names}),
        encoding="utf8",
    )
    print(size, len(names), len(data), sum(row[1] for row in data.values()))


if __name__ == "__main__":
    build()
