"""Validate a private, layout-matched release snapshot before compiling."""
import hashlib
import json
import struct
from pathlib import Path

LOCAL = Path(__file__).resolve().parents[1] / "local"
LAYOUT = ("game.h", "supplement.h", "resident.h", "menu_assets.h", "room_hud.h",
          "title.bin", "title-button.bin", "menu-font.bin")
ART = ("room-hud.bin", "tool-pages.bin", "resident.bin", "icon.icn",
       "banner.bnr", "base.romfs")


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def validate(local):
    manifest = json.loads((local / "pinned-art.json").read_text("utf8"))
    base = local / "release-art"
    for folder, names in ((local, LAYOUT), (base, ART)):
        for name in names:
            if digest(folder / name) != manifest[name]:
                raise ValueError(f"Pinned release mismatch: {name}")
    for name in ("room-hud.bin", "tool-pages.bin", "resident.bin"):
        if (local / name).stat().st_size != (base / name).stat().st_size:
            raise ValueError(f"Changed asset layout: {name}")

    # The exhibits tag includes the artwork and must match openBank().
    with (base / "base.romfs").open("rb") as f:
        f.seek(4096)
        magic, version, length, count = struct.unpack("<4I", f.read(16))
        if (magic, version, length, count) != (
                0x3953464E, 1, (base / "base.romfs").stat().st_size, 10):
            raise ValueError("Invalid release RomFS")
        f.seek(7 * 20, 1)
        offset, size = struct.unpack("<II", f.read(8))
        f.seek(offset)
        magic, tag, total = struct.unpack("<III", f.read(12))
        if magic != 0x3154534E or total != size:
            raise ValueError("Invalid release exhibits")
    (local / "pinned_art.h").write_text(
        f'_Static_assert(EXHIBITS_SIZE == {size}u, "Exhibits layout");\n'
        f'#undef EXHIBITS_TAG\n#define EXHIBITS_TAG {tag}u\n', encoding="ascii")
    print(f"Verified pinned release assets (exhibits {tag:08x})")


if __name__ == "__main__":
    validate(LOCAL)
