"""Composite the player's optional local remaster layers with the ACG game data.

The game owns glyphs, math, colour codes, direction markers and hit boxes.
No network calls. Generated art is never needed to compile a normal build.
"""
import hashlib
import json
import os
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

local = Path(__file__).resolve().parents[1] / "local"
work = local / "legacy-gen"
hd = bool(os.environ.get("NATIVE999_HD"))
LZ = Image.Resampling.LANCZOS
WHITE = "#ffffff"
INK = "#10223a"
TAB_NAMES = (
    "关于数字根", "逃脱模式中的操作", "剧情模式中的操作", "item画面的操作",
    "file画面的操作", "map画面的操作", "计算画面的操作",
    "逃脱的知识1", "逃脱的知识2", "逃脱的知识3", "逃脱的知识4",
)
# From the Chinese cartridge in recordTitles order. The game resolves the row
# AFTER checking the inventory flag. No extra entry is exposed by this table.
RECORD_NAMES = (
    "关于数字根", "病历", "航海日记", "航海图", "与爱丽丝相关的资料",
    "摩斯密码表", "进制表", "书房的航海图", "摩斯密码表1", "摩斯密码表2",
    "摩斯密码表3", "9 面积算的资料", "9 年前的照片", "四叶的笔记", "推车君的说明书",
)


@lru_cache(None)
def master(key):
    manifest = json.loads((work / "checked.json").read_text(encoding="utf-8-sig"))
    path = work / "masters" / (key + ".png")
    if hashlib.sha256(path.read_bytes()).hexdigest() != manifest[key]:
        raise ValueError("Unreviewed texture: " + key)
    with Image.open(path) as im:
        return im.convert("RGBA" if key == "hud" or key.startswith("items-") else "RGB")


@lru_cache(None)
def font(size, bold):
    return ImageFont.truetype("C:/Windows/Fonts/msyh" + ("bd" if bold else "") + ".ttc", size)


def caption(im, text, x, y, size, color=INK, stroke=0, outline=INK, bold=True, limit=0):
    d = ImageDraw.Draw(im)
    f = font(size, bold)
    l, t, r, b = d.textbbox((0, 0), text, font=f)
    if limit and r-l + 2*stroke > limit:
        raise ValueError("Label would clip: " + text)
    d.text((round(x-(l+r)/2), round(y-(t+b)/2)), text, font=f, fill=color,
           stroke_width=stroke, stroke_fill=outline)


def scene(key, src):
    if key.startswith("title-"):
        full = master("title")
        y = int(key[-1]) * full.height//2
        im = full.crop((0, y, full.width, y + full.height//2)).resize((512,384), LZ)
        if not y:
            # Use real glyphs on the six credit tiles. A generative pass
            # confused the radical of the fourth character.
            for j, c in enumerate("ACG汉化组"):
                top = (146, 181, 216, 252, 289, 324)[j]
                ImageDraw.Draw(im).rectangle((453, top+1, 483, top+30), fill="#fcfbff")
                caption(im, c, 468, top+16, 28, "#071831", limit=31)
        return im, "ImageGen · ACG 署名单独排字"
    if key.startswith("map-"):
        im = master("map").resize((512,384), LZ)
        # The camera sprite is the only changing region in the three captures.
        # Select exact DS pixels from each capture, including the white halo.
        imgs = [np.asarray(Image.open(local/"reference"/f"map{i}.png").convert("RGB"))[:192]
                for i in (1,2,3)]
        other = [i for i in range(3) if i != int(key[-1])-1]
        rgb = np.asarray(src)
        # Use the view with a different camera anchor to include common pixels.
        x = 91 if key == "map-3" else 148
        mask = np.any(rgb != imgs[other[-1]],axis=2)
        yy, xx = np.indices(mask.shape)
        region = (abs(xx-x)<13) & (abs(yy-99)<13)
        mask &= region
        assert 75 < mask.sum() < 440
        im.paste(src.resize(im.size,Image.Resampling.NEAREST), (0,0),
                 Image.fromarray(mask).resize(im.size,Image.Resampling.NEAREST))
        caption(im,"3 等船室",278,345,25,WHITE,3,"#00050f")
        return im, "ImageGen · 共用舱室底图 / 原版方向标"
    raise ValueError(key)


def paper_layer(key, src):
    idx = (0, 6, 8, 138).index(int(key[-3:]))
    paper = master("paper")
    a = paper.width//2
    b = paper.height//2
    x,y = (idx%2)*a,(idx//2)*b
    out = paper.crop((x,y,x+a,y+b)).resize((256,256), LZ)
    if not idx:
        # The photo UV is only 93 pixels across. The back is handled by
        # photo_back() on the separate UV island exactly as in the ACG build.
        return out
    original = src.resize(out.size, LZ)
    if idx == 3:
        # Preserve the complete two-colour phrase, not generated handwriting.
        out.paste(original.crop((0,32,256,83)), (0,32))
    else:
        data = np.array(original,dtype=int)
        ink = np.maximum(data[:,:,0]-data[:,:,2],data[:,:,2]-data[:,:,0])
        mask = Image.fromarray(np.clip((ink-7)*6,0,255).astype("u1"))
        out.paste(original,(0,0),mask)
    return out


def utility(files, calc, blank):
    """Pack the file and calculator chrome. All captions use a font layer."""
    if hd:
        sheet = master("tools")
        assert sheet.size == (1024,1536)
        f = sheet.crop((0,0,1024,768))
        # Restore the empty leather behind the tabs; the number of actual
        # tabs is determined by the running VM. No stale tab or 'new' mark.
        for x in range(152,870,36):
            f.paste(sheet.crop((121,117,157,661)),(x,117))
        tab = sheet.crop((173,390,852,475))
        c = sheet.crop((0,768,1024,1536))
        for text,x,y in (("L  返回",121,53), ("调查  R",902,53)):
            caption(f,text,x,y,53,WHITE,5,limit=226)
        for side, cx in ((-1,124),(1,899)):
            for r,color in ((36,INK),(27,WHITE)):
                ImageDraw.Draw(f).polygon([(cx+side*r,717),(cx-side*r,717-r),
                                           (cx-side*r,717+r)],fill=color)
        for i,text in enumerate("12345+−67890×="):
            col = i%7
            x = (112,236,360,484,608,789,914)[col]
            caption(c,text,x,437+124*(i//7),77,INK if col<5 else WHITE,limit=106)
        caption(c,"Y  返回",130,704,54,WHITE,5,limit=217)
        caption(c,"数字根",470,688,56,INK)
        caption(c,"CLEAR",814,688,56,INK)
        f = f.resize((768,576), LZ)
        c = c.resize((768,576), LZ)
        tab = tab.resize((340,40),LZ)
    else:
        f = Image.fromarray(files.astype("u1")).resize((768,576),LZ)
        c = Image.fromarray(calc.astype("u1")).resize((768,576),LZ)
        tab = Image.fromarray(blank.astype("u1")).resize((340,40),LZ)
    strips = []
    for title in TAB_NAMES + RECORD_NAMES:
        strip = tab.copy()
        caption(strip,title,170,21,26,INK,limit=320)
        strips.append(strip)
    assert len(strips)==26
    return f,c,strips
