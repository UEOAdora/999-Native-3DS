"""Offline checks for an illustrated build. Read only the build, never saves."""
from pathlib import Path
import csv
import json
import re
import numpy as np
from PIL import Image

from legacy_pack import local, work, master, TAB_NAMES, RECORD_NAMES
from tiles import morton_order


def islands(mask):
    cells = set(zip(*np.nonzero(mask)))
    sizes = []
    while cells:
        pending = [cells.pop()]
        n = 0
        while pending:
            y,x = pending.pop()
            n += 1
            for dy in (-1,0,1):
                for dx in (-1,0,1):
                    p = (y+dy,x+dx)
                    if p in cells:
                        cells.remove(p)
                        pending.append(p)
        sizes.append(n)
    return sizes


def check():
    inventory = local / "legacy/hud"
    manifest = json.loads((work/"checked.json").read_text(encoding="utf-8-sig"))
    for key in manifest:
        master(key)
    with (inventory/"inventory.csv").open(encoding="utf-8-sig") as f:
        rows = list(csv.DictReader(f))
    ids = [r for r in rows if r["file"].startswith("icon-")]
    assert len(ids)==141
    assert len([r for r in ids if "独立底图" in r["processing"]])==19
    hud = (local/"room-hud.bin").read_bytes()
    head = (local/"room_hud.h").read_text()
    n = int(re.search(r"HUD_ITEMS (\d+)",head)[1])
    for i,r in enumerate(ids):
        assert r["file"] == f"icon-{i:03d}.png"
        with Image.open(inventory/"3x"/r["file"]) as im:
            assert im.size==(72,72)
            a,b,c,d = (np.array(im,dtype=np.uint16)>>4).transpose(2,0,1)
            data = ((a<<12)|(b<<8)|(c<<4)|d).astype("<u2").tobytes()
        assert data == hud[2*n:2*n+len(data)],i
        n+=72*72
    assert len(hud)==n*2
    print("All 141 icon slots match the packed RGBA4 sprites")
    def detail(i):
        with Image.open(inventory/"detail"/f"icon-{i:03d}.png") as im:
            return np.array(im.convert("RGB"),dtype=int)
    for i in (6,8):
        r,g,b=detail(i).transpose(2,0,1)
        diff = b-r if i==6 else r-b
        assert diff.max()>130 and diff.min()>-65
        assert all((m>90).sum()>700 for m in np.split(diff,2,axis=1))
    assert (detail(138)[:,:,0]-detail(138)[:,:,1]>100).sum()>600
    for i in range(84,91):
        a=detail(i)
        parts=islands(a.max(axis=2)<65)
        # Single dark outline + distinct black spades, no corner rank fragments.
        pips = [s for s in parts if 230<s<1400]
        assert len(pips)==i-82,(i,parts)
    for seq in [(50,51,52),(69,70,71)]:
        assert len({detail(i).tobytes() for i in seq})==3
    print("ACG paper colours, distinct dial and pop-up states, cards 2 through 8 OK")
    tools=(local/"tool-pages.bin").read_bytes()
    assert len(tools)==2*(768*672+1024*992)
    blocked=np.frombuffer(tools,dtype="<u2",offset=768*672*2).reshape(124,128,64)
    t=blocked[:,:,np.argsort(morton_order(8))]
    sheet=t.reshape(124,128,8,8).transpose(0,2,1,3).reshape(992,1024)
    tags=[]
    for i in range(len(TAB_NAMES+RECORD_NAMES)):
        x,y=342*(i%3),580+46*(i//3)
        tab = sheet[y:y+40,x:x+340]
        assert tab.shape==(40,340)
        ys,xs=np.nonzero(tab[6:35,6:-6]<0x4000)
        assert len(xs)>100 and 155<(xs.min()+xs.max())/2<174, i
        tags.append(tab.tobytes())
    assert tags[0]==tags[11] and len(set(tags))==25
    print("All 26 handbook/record captions fit, 1 deliberately shared caption")
    with (local/"999-Standalone.3dsx").open("rb") as f:
        executable=f.read(48*1024*1024)
        assert tools in executable and hud in executable
    print("Verified 3DSX contains both matching UI payloads")


if __name__=="__main__":
    check()
