"""Small standalone startup labels, available before the game volume opens."""
from pathlib import Path
from PIL import Image, ImageDraw
from story_font import menu_face

labels = {
    "sd_jp": "日语配音数据包缺失或版本不符",
    "sd_en": "英语配音数据包缺失或版本不符",
    "sd_path": "SD:/3ds/Nonary999/",
    "sd_help": "请补齐对应数据包后重新启动。",
    "sd_back": "按 B 退出，存档不受影响。",
    "title": "音频暂不可用",
    "missing": "未找到 DSP 固件",
    "read": "无法读取 DSP 固件，请检查 SD 卡",
    "invalid": "DSP 固件格式或长度异常",
    "hash": "DSP 固件数据校验失败",
    "failed": "音频初始化失败，请重试或重启主机",
    "path": "SD:/3ds/dspfirm.cdc",
    "step1": "1   按 L + 十字键下 + SELECT 打开 Rosalina",
    "step2": "2   选择 Miscellaneous options...",
    "step3": "3   选择 Dump DSP firmware",
    "back": "导出成功后，关闭 Rosalina 并重试。",
    "retry": "A   重新检测",
    "mute": "B   静音继续",
    "note": "静音仅本次生效，存档不受影响。",
    "again": "仍未通过，请检查固件后重试。",
}

if __name__ == "__main__":
    font = menu_face()
    lines = ["typedef struct { int width; u8 bits[20][46]; } DspLabel;"]
    for key, text in labels.items():
        mask = Image.new("1", (600, 32))
        ImageDraw.Draw(mask).text((2, 2), text, font=font, fill=1)
        mask = mask.crop(mask.getbbox())
        w, h = mask.size
        assert w <= (280 if key in ("back", "note", "again") else 368) and h <= 20, text
        image = Image.new("1", (368, 20))
        image.paste(mask, (0, (20-h)//2))
        lines.append(f"static const DspLabel dsp_{key} = {{{w},{{")
        data = image.tobytes()
        for i in range(0, len(data), 46):
            lines.append("{" + ",".join(map(str, data[i:i+46])) + "},")
        lines.append("}};")
    dest = Path(__file__).resolve().parents[1] / "local/dsp_labels.h"
    dest.write_text("\n".join(lines)+"\n", encoding="ascii")
