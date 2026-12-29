"""Build title textures from the player's ACG ROM and UI glyphs from the local font."""

import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageFont
from tiles import tiles
import story_font


def extract_title(state, frame, local):
    tag = b"LCDM" + struct.pack("<II", 1, 0xA4000)
    vram = memoryview(state)[state.index(tag) + len(tag) :]
    rgb = np.asarray(frame).astype(np.uint16) >> 3
    reference = rgb[..., 0] | (rgb[..., 1] << 5) | (rgb[..., 2] << 10)
    texture = np.zeros((512, 256), dtype="<u2")
    # The original BG maps consist of consecutive 8-bit tiles in palette 1.
    for index, (base, pal) in enumerate(((0x48000, 0x9C200), (0x28000, 0x94200))):
        idx = np.frombuffer(vram, "u1", 256 * 192, base)
        idx = idx.reshape(24, 32, 8, 8).transpose(0, 2, 1, 3).reshape(192, 256)
        bg = np.frombuffer(vram, "<u2", 256, pal)[idx]
        diff = bg != reference[192 * index : 192 * (index + 1)]
        if index:
            # Start button and the two arrows are separate sprites.
            assert diff[84:108, 33:223].sum() > 3000
            diff[84:108, 33:223] = False
        assert not diff.any(), "Unexpected DeSmuME title layout"
        texture[192 * index : 192 * (index + 1)] = (
            ((bg & 31) << 11) | ((bg & 992) << 1) | ((bg >> 10) & 31)
        )
    (local / "title.bin").write_bytes(tiles(texture, 8).tobytes())
    # Keep the original frame and pointers in DS BGR555. The renderer uses
    # only the bezel and blank fill when drawing the other labels.
    (local / "title-button.bin").write_bytes(reference[276:300].astype("<u2").tobytes())


def labels():
    return {
        "NEW": "从头开始",
        "LOAD": "继续游戏",
        "FLOW": "分支地图",
        "LOCATE": "X  回到原位",
        "LOCKED": "尚未到达",
        "SET": "系统设置",
        "DOOR": "选门记录",
        "BACK": "返回",
        "READ": "读取存档",
        "TABWRITE": "保存",
        "TABREAD": "读取",
        "AUTO": "自动",
        "SPECIAL": "特别",
        "RETURN": "跳转前",
        "EMPTY": "空栏位",
        "OLD": "旧存档",
        "OVER": "覆盖这份手动存档？",
        "LOADQ": "读取这份记录？",
        "JUMPSAFE": "可从特别记录返回跳转前",
        "LOADSAFE": "当前位置将保留在特别记录中",
        "GO": "跳转到这里？",
        "PREV": "上一页",
        "NEXT": "下一页",
        "RECORDS": "L / R   切换分类",
        "ERROR": "资源读取失败",
        "STOPPED": "无法继续，请返回标题读取记录",
        "STORY": "剧情",
        "BRANCH": "选择",
        "ESCAPE": "调查",
        "NEWEST": "最新",
        "GRID": "数独",
        "REPLAY": "Y  重听",
        "PAUSEVOICE": "Y  停止",
        **{"SLOT" + str(i): f"手动 {i + 1:02d}" for i in range(12)},
        **{"AUTO" + str(i): f"自动 {i + 1:02d}" for i in range(4)},
        **{"PG" + str(i): f"{i + 1} / 3" for i in range(3)},
        **{"N" + str(i): c for i, c in enumerate("0123456789/:")},
        "HOME": "返回标题",
        "LOG": "对话记录",
        "SAVE": "存取档",
        "MAP": "地图",
        "CALC": "计算器",
        "FILE": "文件",
        "YES": "确定",
        "NO": "取消",
        "TO_TITLE": "返回标题画面？",
        "LOST": "将自动保存当前进度",
        "MENU": "游戏菜单",
        "VOICE": "角色语音",
        "MUSIC": "背景音乐",
        "SE": "游戏音效",
        "MOVIE": "影片声音",
        "SPEED": "文字速度",
        "SLOW": "慢速",
        "NORMAL": "标准",
        "FAST": "快速",
        "INSTANT": "瞬显",
        "DEFAULT": "X  默认",
        "APPLY": "A  保存",
        "CANCEL": "B  取消",
        "WRITE_ERR": "设置未能保存，请重试",
        "HELP": "方向键选择    A 确定    B 返回",
        "LOCK": "当前剧情暂未开放",
        "UP": "向上",
        "DOWN": "向下",
        "JUMP": "A  跳转",
        "CONFIRM": "A  确认跳转",
        "CLOSE": "B  返回",
        **{"P" + str(i): f"{10 * i}%" for i in range(16)},
    }


def menu_atlas():
    font = story_font.menu_face()
    digits = ImageFont.truetype("C:/Windows/Fonts/simsun.ttc", 14)
    title = ImageFont.truetype("C:/Windows/Fonts/msyh.ttc", 21)
    data = bytearray()
    header = ["// Generated from the local system font."]
    strings = labels()
    for key in ("NEW", "LOAD", "READ", "FLOW", "SET"):
        strings["TITLE_" + key] = strings[key]
    for name, text in strings.items():
        large = name.startswith("TITLE_")
        stamp = name.startswith("N") and name[1:].isdigit()
        face = title if large else digits if stamp else font
        mask = face.getmask(text, mode="L" if large else "1")
        # Remove font bearings before centering the button label.
        image = Image.frombytes("L", mask.size, bytes(mask))
        mask = image.crop(image.getbbox())
        w, h = mask.size
        assert w <= (8 if stamp else 294) and h <= (26 if large else 18), name
        header.append(f"#define UI_{name} {len(data)}")
        data += struct.pack("<HB", w, h) + mask.tobytes()
    return data, "\n".join(header) + "\n"


def build(local):
    data, header = menu_atlas()
    (local / "menu-font.bin").write_bytes(data)
    (local / "menu_assets.h").write_text(header, encoding="ascii")


if __name__ == "__main__":
    local = Path(__file__).resolve().parents[1] / "local"
    build(local)
    story_font.build(local)
