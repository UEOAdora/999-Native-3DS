"""Package a homebrew CIA with a private single-file RomFS staging area."""
import os
import sys
import shutil
import tempfile
import subprocess
import wave
from pathlib import Path

import numpy as np
from PIL import Image

from image_pack import build, cache, local, root, smdh, pinned, write_volume
from tiles import morton_order


def metadata(work, banner):
    (work / "icon.icn").write_bytes(smdh())
    if pinned:
        shutil.copyfile(local / "release-art/banner.bnr", work / "banner.bnr")
        return
    # Decode the upper screen from the imported DS title.
    tiled = np.fromfile(local / "title.bin", "<u2").reshape(64, 32, 64)
    pixels = tiled[:24, :, np.argsort(morton_order(8))]
    pixels = pixels.reshape(24, 32, 8, 8).transpose(0, 2, 1, 3).reshape(192, 256)
    rgb = np.stack([pixels >> 11 << 3, (pixels >> 5 & 63) << 2,
                    (pixels & 31) << 3], axis=-1)
    title = Image.fromarray(rgb.astype("u1"))
    if os.environ.get("NATIVE999_HD"):
        with Image.open(local / "legacy/2x/title-0.png") as screen:
            title = screen.convert("RGB")
    banner_image = Image.new("RGB", (256, 128))
    banner_image.paste(title.resize((170, 128), Image.Resampling.LANCZOS), (43, 0))
    banner_image.save(work / "banner.png")
    with wave.open(str(work / "silent.wav"), "wb") as audio:
        audio.setparams((1, 2, 16000, 0, "NONE", ""))
        audio.writeframes(bytes(8000))
    subprocess.run([banner, "makebanner", "-i", "banner.png", "-a", "silent.wav",
                    "-o", "banner.bnr"], cwd=work, check=True)


def tool(name):
    exe = shutil.which(name) or next((local / "cia").rglob(name + ".exe"), None)
    if not exe:
        raise FileNotFoundError(f"Install {name} in local/cia/ or on PATH")
    return Path(exe).resolve()


def main():
    makerom, banner = tool("makerom"), tool("bannertool")
    split = sys.argv[1:] == ['--split']
    if not split:
        build()
    with tempfile.TemporaryDirectory(dir=local) as tmp:
        work = Path(tmp)
        metadata(work, banner)
        rom = work / "romfs"
        rom.mkdir()
        with (rom / "data.bin").open("wb") as data:
            if split:
                data.write(b"N999SD01")
            else:
                write_volume(data)
        rsf = root / "tools/native999.rsf"
        if os.environ.get("NATIVE999_VOICE") == "en":
            # Allow both regional audio builds to coexist on the HOME menu.
            text = rsf.read_text(encoding="utf8")
            if text.count("UniqueId: 0xF999A") != 1:
                raise ValueError("Unexpected title ID in native999.rsf")
            rsf = work / "english.rsf"
            rsf.write_text(text.replace("UniqueId: 0xF999A", "UniqueId: 0xF999B")
                           .replace("CTR-P-N999", "CTR-P-E999"), encoding="utf8")
        output = work / "native.cia"
        subprocess.run([
            makerom, "-f", "cia", "-target", "t", "-rsf", rsf,
            "-elf", local / "main.elf", "-icon", "icon.icn", "-banner", "banner.bnr",
            "-DAPP_ROMFS=romfs", "-o", output, "-v"
        ], cwd=work, check=True)
        low, high = (0, 128 << 20) if split else (cache.stat().st_size, 2**32)
        if not low < output.stat().st_size < high:
            raise ValueError("Unexpected CIA size")
        output.replace(local / ("999-Split.cia" if split else "999-Native.cia"))


if __name__ == "__main__":
    main()
