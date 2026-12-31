"""Verify a complete Nonary999 SD tree, or export changed blocks to a fresh tree."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil

DIRECTORY = Path("3ds/Nonary999")


def read_manifest(path, language):
    info = json.loads(path.read_text("ascii"))
    if info["format"] != 1 or info["language"] != language:
        raise ValueError(f"{path}: incompatible manifest or voice")
    sizes = {}
    at = 0
    for part in info["parts"]:
        key, size = part["sha256"], part["size"]
        if (not re.fullmatch("[0-9a-f]{64}", key) or part["offset"] != at or
                type(size) is not int or not 0 < size <= 32 << 20 or
                sizes.setdefault(key, size) != size):
            raise ValueError(f"{path}: invalid block at {at}")
        at += size
    if at != info["size"] or not 0 < at < 2**32:
        raise ValueError(f"{path}: invalid volume size")
    return sizes


def check(path, key, size):
    with path.open("rb") as f:
        if f.read(40) != b"N999SD01" + bytes.fromhex(key) or path.stat().st_size != size + 40:
            raise ValueError(f"{path}: wrong header or length")
        h = hashlib.sha256()
        for buf in iter(lambda: f.read(1 << 20), b""):
            h.update(buf)
        if h.hexdigest() != key:
            raise ValueError(f"{path}: content mismatch")


def run(language, sd, previous=None, output=None):
    folder = sd / DIRECTORY
    manifest = folder / (language + ".json")
    sizes = read_manifest(manifest, language)
    old = read_manifest(previous, language) if previous else {}
    for key, size in sizes.items():
        check(folder / (key + ".bin"), key, size)
    print(f"Verified {len(sizes)} unique blocks ({sum(sizes.values())} bytes)")
    if output is None:
        return
    changed = sizes.keys() - old.keys()
    if not changed:
        print("No new blocks. CIA-only update.")
        return
    dest = output / DIRECTORY
    dest.mkdir(parents=True, exist_ok=False)
    for key in sorted(changed):
        name = key + ".bin"
        shutil.copyfile(folder / name, dest / name)
        check(dest / name, key, sizes[key])
    shutil.copyfile(manifest, dest / manifest.name)
    print(f"Update: {len(changed)} blocks ({sum(sizes[k]+40 for k in changed)} bytes)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("language", choices=["jp", "en"])
    parser.add_argument("sd", type=Path, help="New complete SD root")
    parser.add_argument("--previous", type=Path, help="Old manifest for the same voice")
    parser.add_argument("--output", type=Path, help="Fresh SD tree for the delta")
    args = parser.parse_args()
    if bool(args.previous) != bool(args.output):
        parser.error("--previous and --output must be used together")
    run(args.language, args.sd, args.previous, args.output)
