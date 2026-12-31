"""Emit an SD-backed equivalent of write_volume and a compiled read-only index."""
import hashlib
import json
import os
from pathlib import Path
import struct
import sys

CHUNK = 32 << 20
MAGIC = b"N999SD01"


def pack(folder, volume, demo, prefix, banks, language):
    folder.mkdir(parents=True, exist_ok=True)
    with volume.open("rb") as src:
        src.seek(4096)
        magic, version, length, count = struct.unpack("<4I", src.read(16))
        if (magic, version, length, count) != (0x3953464E, 1, volume.stat().st_size, len(banks)):
            raise ValueError("Invalid resource volume")
        bounds = [0] + [struct.unpack("<5I", src.read(20))[0] for _ in banks]
    total = length + demo.stat().st_size
    bounds += [length, total]
    if len(prefix) != 4096 or total >= 2**32 or bounds[1] < 8192 or sorted(set(bounds)) != bounds:
        raise ValueError("Invalid resource boundaries")
    parts = []
    # Restart chunking at each bank so a resized voice bank cannot shift every movie.
    for name, start, end in zip(["index", *banks, "demo"], bounds, bounds[1:]):
        with (demo if start == length else volume).open("rb") as src:
            src.seek(0 if start == length else start)
            for pos in range(start, end, CHUNK):
                size = min(end - pos, CHUNK)
                block = src.read(size)
                if len(block) != size:
                    raise EOFError(name)
                if pos == 0:
                    block = prefix + block[4096:]
                key = hashlib.sha256(block).hexdigest()
                path = folder / (key + ".bin")
                header = MAGIC + bytes.fromhex(key)
                valid = False
                if path.is_file() and path.stat().st_size == size + len(header):
                    with path.open("rb") as old:
                        valid = old.read(len(header)) == header and old.read() == block
                if not valid:
                    temp = path.with_suffix(f".{os.getpid()}.partial")
                    with temp.open("wb") as out:
                        out.write(header)
                        out.write(block)
                    temp.replace(path)
                parts.append(dict(bank=name, offset=pos, size=size, sha256=key))
    manifest = dict(format=1, language=language, size=total, parts=parts)
    dest = folder / (language + ".json")
    temp = dest.with_suffix(".partial")
    temp.write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii")
    temp.replace(dest)
    lines = [f"#define SD_TOTAL {total}u", "static const SdPart sdParts[] = {"]
    for p in parts:
        key = p["sha256"]
        header = ", ".join(map(str, MAGIC + bytes.fromhex(key)))
        lines.append(f'  {{{p["offset"]}u, {p["size"]}u, "/3ds/Nonary999/{key}.bin", {{{header}}}}},')
    print(language, len(parts), "SD parts,", total, "bytes")
    return "\n".join(lines + ["};", ""])


if __name__ == "__main__":
    from image_pack import build, cache, local, names, rom_header
    build()
    demo = local / "title-demo.bin"
    if f"#define DEMO_SIZE {demo.stat().st_size}u" not in (local / "title_demo.h").read_text("ascii").splitlines():
        raise ValueError("Rebuild title demo first")
    header = rom_header(cache.stat().st_size + demo.stat().st_size)
    index = pack(Path(sys.argv[1]) / "3ds/Nonary999", cache, demo, header, names,
                 os.environ["NATIVE999_VOICE"])
    (local / "sd_volume.h").write_text(index, encoding="ascii")
