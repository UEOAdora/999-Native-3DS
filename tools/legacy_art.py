"""Prepare small local textures for the 3DS renderer. Never touch VM offsets."""
import csv
import hashlib
import os
from pathlib import Path
import sys

import numpy as np
import legacy_pack as hdpack
from PIL import Image, ImageDraw, ImageFont

from tiles import tiles, morton_order

local = Path(__file__).resolve().parents[1] / "local"
cache = local / "legacy"
LANCZOS = Image.Resampling.LANCZOS


def rgb565(tex):
    px = np.asarray(tex, dtype=np.uint16)
    v = np.stack([px >> 11, px >> 5 & 63, px & 31], axis=-1)
    return Image.fromarray(np.rint(v * (255.0 / np.array([31, 63, 31]))).astype("u1"))


def pack(im):
    r, g, b = np.asarray(im, dtype=np.uint16).transpose(2, 0, 1)
    return ((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)).astype("<u2")


def title_screens():
    raw = np.fromfile(local / "title.bin", "<u2").reshape(64, 32, 64)
    rows = raw[:48, :, np.argsort(morton_order(8))]
    screens = rows.reshape(48, 32, 8, 8).transpose(0, 2, 1, 3).reshape(2, 192, 256)
    return [rgb565(s) for s in screens]


class ArtPass:
    def __init__(self):
        self.ai = os.environ.get("NATIVE999_SR") == "1"
        self.net = None
        self.rows = []
        for folder in ("source", "2x", "cache"):
            (cache / folder).mkdir(exist_ok=True, parents=True)

    def enhance(self, key, image, source, weight=0.45, protect=None):
        name = key + ".png"
        image.save(cache / "source" / name)
        wide = image.resize((image.width * 2, image.height * 2), LANCZOS)
        method = "Lanczos"
        if hdpack.hd and key.startswith(("map-", "title-")):
            wide, method = hdpack.scene(key, image)
        elif hdpack.hd and source.startswith("NDS ACG"):
            wide = hdpack.paper_layer(key, image)
            method = "ImageGen · ACG 原字层"
        elif self.ai and weight:
            # Only local inputs reach the optional Vulkan backend. Cache by
            # pixel content so that repeated inventory slots share one result.
            sig = hashlib.sha256(b"realesr-animevideov3-x2" + image.tobytes()).hexdigest()
            path = cache / "cache" / (sig + ".png")
            if not path.is_file():
                if self.net is None:
                    sys.path.insert(0, str(local / "sr" / "pylib"))
                    from realesrgan_ncnn_py import Realesrgan
                    self.net = Realesrgan(gpuid=0, model=0)
                result = self.net.process_pil(image)
                assert result.size == wide.size and result.mode == "RGB"
                result.save(path)
            with Image.open(path) as sr:
                wide = Image.blend(wide, sr, weight)
            method = f"Real-ESRGAN x2 {weight:.0%} + Lanczos"
        if protect:
            wide = protect(image, wide)
            method += " + " + protect.__name__
        wide.save(cache / "2x" / name)
        self.rows.append([name, source, *image.size, *wide.size, method])
        return pack(wide)


def photo_back(src, dst):
    # The ACG reverse is a distinct UV island. Print ONLY on that island.
    # Never expose it in the 2D icon, in scene art, or on the outward face.
    # Keep the edge, substrate and neighbouring strips from the source.
    back = src.resize(dst.size, LANCZOS)
    dst.paste(back.crop((0, 128, 186, 254)), (0, 128))
    ink = ImageDraw.Draw(dst)
    face = ImageFont.truetype("C:/Windows/Fonts/msyh.ttc", 19)
    for y, words in [(170, "金.木.水 = 11.12.13"), (214, "金.银.铜 = 11.21.31")]:
        # Use the actual paper from above the lettering.
        dst.paste(back.crop((5, 135, 181, 159)), (5, y - 12))
        bounds = ink.textbbox((0, 0), words, font=face)
        w, h = bounds[2]-bounds[0], bounds[3]-bounds[1]
        assert w <= 170 and h <= 23
        ink.text((92-w//2-bounds[0], y-h//2-bounds[1]), words, font=face,
                 fill=(33, 28, 36), stroke_width=0)
    return dst


def original_ink(src, dst):
    # Handwritten Chinese stays completely outside neural reconstruction.
    # Preserve the red and blue channels even at oblique viewing angles.
    v = np.asarray(dst, dtype=float)
    paper = np.percentile(v, 90, axis=(0, 1))
    v = paper + (v - paper) * 1.13
    return Image.fromarray(np.clip(v, 0, 255).astype("u1"))


def add_legacy(get, db, put, table, macro):
    from clue_art import CABIN, MEMO, PHOTO, acg_model
    from data import script, story
    from extra import parse_model

    art = ArtPass()
    screens = []
    for i, im in enumerate(title_screens()):
        px = art.enhance(f"title-{i}", im, "NDS ACG / title", 0.52)
        screens.append(put(tiles(px, 8).tobytes()))
    table("unsigned int", "titleHD", screens)
    maps = []
    for i in (1, 2, 3):
        with Image.open(local / "reference" / f"map{i}.png") as file:
            im = file.convert("RGB").crop((0, 0, 256, 192))
        px = art.enhance(f"map-{i}", im, "NDS ACG / cabin map", 0.28)
        maps.append(put(tiles(px, 8).tobytes()))
    table("unsigned int", "mapsHD", maps)

    first = [story.d(k)[1:] for k in script("a01")[2] if k.startswith(b"^")]
    rest = [db["tokens"][i[1]][1:].replace("予備", "β備") for i in db["items"]]
    index, offsets = {}, []
    for j, name in enumerate(first + rest):
        acg = name in (CABIN if j < len(first) else (MEMO,))
        raw = get("/item/" + name + ".b3d")
        tex = (acg_model(name, raw) if acg else parse_model(raw))[0]
        if hdpack.hd:
            from ds_item import model
            if tex != model(name)[0]:
                raise ValueError(f"Unexpected ACG texture for slot {j}")
        image = rgb565(np.frombuffer(tex, "<u2").reshape(128, 128))
        source = ("NDS ACG" if acg else "PC") + " / " + name
        if name == PHOTO and acg:
            weight, fn = 0.48, photo_back
        elif acg:
            weight, fn = 0, original_ink
        else:
            weight, fn = 0.36, None
        px = art.enhance(f"item-{j:03d}", image, source, weight, fn)
        payload = px.tobytes()
        if payload not in index:
            index[payload] = put(payload)
        offsets.append(index[payload])
    table("unsigned int", "modelsHD", offsets)
    macro("LEGACY_SR", int(art.ai))
    with (cache / "inventory.csv").open("w", newline="", encoding="utf-8-sig") as stream:
        csv.writer(stream).writerows([
            ["file","source","width","height","new_width","new_height","processing"],
            *art.rows,
        ])
    print("Legacy art", len(art.rows), "textures,", len(index), "distinct item sheets")
