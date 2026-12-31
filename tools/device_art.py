"""Build the touch controls directly from the user's PC minigame atlases."""
import io
import sys
from pathlib import Path
import numpy as np
from PIL import Image
from world_assets import open_pc, local

sys.path.insert(0, str(local / "pylib"))
import lz4.block as lz


def build_controls():
    get, fh, *_ = open_pc()
    rows, names, blob = [], [], bytearray()

    def group(label, scene, keys, w, h, trim=True):
        names.append(f"#define ART_{label} {len(rows)}")
        for key in keys:
            path = "/bg/minigame/" + scene + "/resource/" + key
            raw = get(path + ".dds") or get(path + ".png")
            if not raw:
                raise ValueError("Missing control " + path)
            im = Image.open(io.BytesIO(raw)).convert("RGBA")
            if trim:
                im = im.crop(im.getbbox())
                im.thumbnail((w, h), Image.Resampling.LANCZOS)
            else:
                im = im.resize((w, h), Image.Resampling.LANCZOS)
            r, g, b, a = np.array(im, dtype=np.uint16).transpose(2, 0, 1)
            rgb = np.where(a >= 100, (r >> 3) << 11 | (g >> 2) << 5 | b >> 3 | 1, 0)
            data = lz.compress(rgb.astype("<u2").tobytes(), store_size=False)
            rows.append(f"{{{len(blob)},{len(data)},{im.width},{im.height}}},")
            blob.extend(data)

    def series(prefix, n, start=0):
        return [prefix + str(i) for i in range(start, start+n)]

    try:
        group("ARROWS", "b31_gear", ["icon_cangeplate_ul", "icon_cangeplate_ur"], 42, 52)
        group("LOWER", "b31_gear", ["icon_cangeplate_lr"], 60, 35)
        group("PICTURE", "a11_trickingpicture",
              ["icon_changepanel_yoko", "icon_changepanel_naname"], 34, 30)
        group("VERTICAL", "a11_trickingpicture", ["icon_changepanel_tate"], 19,34)
        group("PICBG", "a11_trickingpicture", ["bg_sub"],320,182,False)
        group("LIGHT", "b21_lightsout", ["redpanel", "greenpanel"], 46, 46)
        group("CROSS", "a42_cross", ["pnl"+x for x in "d641f59bc"]+["pnlblack"], 44, 44)
        group("PERSON", "a42_nonarygame", series("charctor_", 9, 1), 40, 40)
        group("CYL", "a41_cylinderlock",
              [f"icon_sylinder_{(i+9)%10}{i}{(i+1)%10}" for i in range(10)], 46, 137)
        group("PIN", "b32_lockingdevice1", series("pinhead", 9, 1), 42, 42)
        group("PIN2", "b32_lockingdevice2", series("pinhead", 9, 1), 42, 42)
        group("CART", "b32_oshiguruma",
              ["floor","goal","wall","box","boxgoal","player","coffin"], 30, 30)
        group("PANEL", "c31_panel", ["pnl"+x for x in "emergency"]+["pnl14"], 32, 32)
        group("WAVE", "c32_brainwaves1", ["buttonoff","buttonon"], 70, 90)
        group("WAVE2", "c32_brainwaves2", ["buttonoff","buttonon_1","buttonon_2"], 70, 110)
        group("KEY", "a41_password", list("abcdefghijklmnopqrstuvwxyz"), 27, 27)
        group("KEYBG", "a41_password", ["bg_passwordkeybord"], 320, 182, False)
        group("SPEED_NAMES", "a31_telegraph", ["display_full","display_half","display_slow","display_deadslow","display_stop"], 40, 20)
        group("SPEED", "a31_telegraph", ["bg_telegraph"], 320, 182, False)
        group("COMPASS", "a31_helm", ["bg2_compass"], 150, 150)
        group("COMPASS2", "a42_helm", ["bg2_compass"], 150, 150)
        for i, name in enumerate(["a32_morse", "a42_morse"]):
            group("MORSE"+str(i), name, ["ton", "tu"], 100, 28)
        for i, (scene, prefix) in enumerate([("a12_inputdevice","button_number_"),
                ("a21_inputdevice","button_"), ("a32_inputdevice","button_number_"),
                ("c21_inputdevice","button_")]):
            bg = ["bg_nyuryoku","bg_sub","bg_device","bg_lock"][i]
            group("PADBG"+str(i),scene,[bg], [320,194,320,320][i], [182,165,182,182][i], False)
            if i in (0,2):
                extra=["button_c","button_e"] if i==0 else ["button_number_c","button_number_e"]
                group("PAD"+str(i),scene,series(prefix,10),26,26)
                group("CE"+str(i),scene,extra,42 if i==0 else 26,18 if i==0 else 26)
        group("PIANO", "b11_piano", series("icon_keyboard_",8), 40, 168, False)
        group("BLACK", "b11_piano", series("icon_keyboard_black_",5), 24, 80, False)
        group("CARD", "b12_baccarat", series("card_",6,2), 45, 70)
        group("EXIT1", "b12_exitlockingdevice1", series("card",7,2), 39, 70)
        group("EXIT2", "b12_exitlockingdevice2", series("card",6,2), 45, 70)
        group("SLOT", "b12_slot", ["dia","heart","clover"], 83, 83)
        group("BODYBG","a21_lucyjohn",["bg_johnlucy"],320,182,False)
        for side in ("j","l"):
            for i, part in enumerate(["heart","chest","r_arm","belly","l_leg","r_leg","head","l_arm"]):
                k=side+"_"+part
                path="/bg/minigame/a21_lucyjohn/resource/"+k
                im=Image.open(io.BytesIO(get(path+".png") or get(path+".dds")))
                group("BODY"+side+str(i), "a21_lucyjohn",[k],round(im.width/3),round(im.height/3),False)
    finally:
        fh.close()
    (local / "device-art.bin").write_bytes(blob)
    (local / "device_art.h").write_text("\n".join(names + [
        "static const ControlImage controls[]={", *rows, "};"]), encoding="ascii")
    print("PC mechanism sprites:",len(rows),len(blob))
