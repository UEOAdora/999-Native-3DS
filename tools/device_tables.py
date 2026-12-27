"""Read puzzle setup and validation tables from the supplied DS action scripts."""

import re
from itertools import product

from data import rom, story

TABLES = {
    "a21_lucyjohn": {"ANSWER": 6, "BODY_WEIGHT": (6, 2)},
    "b21_lightsout": {"PRESS_LIMIT": (), "PNL_FIRST_FLAG": (3, 3)},
    "a31_telegraph": {"ANSWER": 10},
    "a31_helm": {"ANSWER": 6},
    "a32_morse": {"ANSWER": 20},
    "a41_password": {"ANSWER": 4},
    "a41_bookshelf": {"ANSWER": 4},
    "a41_cylinderlock": {"ANSWER": 6},
    "a42_cross": {"ANSWER": 6, "DEFAULT_PNL_FLG": 9, "EACH_PNL_VALUE": 9},
    "a42_nonarygame": {"ANSWER": (4, 2), "NOT_OPERATE": (4, 4)},
    "a42_morse": {"ANSWER": 8},
    "a42_helm": {"ANSWER": 7},
    "b31_gear": {"ANSWER_DEP": 3, "BEGIN_DEP": 3, "BASIC_ANGLE": 3},
    "b32_lockingdevice1": {"BEGIN_LAMP": 9},
    "b32_lockingdevice2": {},
    "b32_oshiguruma": {"map": (5, 5)},
    "c31_panel": {"ANSWER": 9},
    "c32_brainwaves1": {"ANSWER": 4, "BTN_VALUE": (4, 2, 4)},
    "c32_brainwaves2": {"ANSWER": 4, "BTN_VALUE": (4, 3, 4), "NUM_AREA_FIG": 4},
}


def tables():
    for name, spec in TABLES.items():
        _, f, s, *_ = story.parse(
            rom.getFileByName("bg/minigame/" + name + "/action.fsb")
        )
        text = " ".join(
            story.desc(o, s)
            for fn, seq in f
            if fn.startswith(b"?_main")
            for _, o in seq
        )
        raw = {}
        for key, num, negative in re.findall(r"\?(\w+) (\d+)\.0 (01 )?20", text):
            raw[key] = int(num) * (-1 if negative else 1)
        for key, src in re.findall(r"\?(map_\d+_\d+) \?(\w+) 20", text):
            raw[key] = raw[src]
        for key, shape in spec.items():
            if isinstance(shape, int):
                shape = (shape,)
            indices = product(*(range(n) for n in shape))
            yield (
                name + "_" + key,
                [raw[key + "".join("_" + str(i) for i in pos)] for pos in indices],
            )


def devices(ints, label):
    for name, vals in tables():
        ints(name, vals)
    ints("letters", [label(chr(65 + i)) for i in range(26)])
    ints(
        "switchLabels",
        [
            label(s)
            for s in (
                "A 交换   L 重置   B 返回",
                "四步内点亮全部灯",
                "A 操作   X 确认   L 重置   B 返回",
                "方向键移动   L 重置   B 返回",
                "方向键选位   A 加   X 减   B 返回",
                "A 转动   X 交换   L 重置   B 返回",
                "A 选数字   X 放入或取下   B 返回",
                "A 切换   X 确认   B 返回",
                "交换身体部位",
                "推车入位",
                "短",
                "长",
                "书架",
                "密码",
                "手轮",
                "转向",
                "发报",
                "十四",
                "组别",
                "当前",
                "步数",
                "目标",
                "合计",
                "慢退",
                "后退",
                "停",
                "前进",
                "全速",
                "头",
                "躯干",
                "左臂",
                "右臂",
                "左腿",
                "右腿",
                "左",
                "右",
                "A 切换   L 重置   B 返回",
                "按 X 验证",
                "四次以内",
                "A 选择   X 撤销   B 返回",
                "全部点亮",
                "横竖斜线之和均为 15",
                "A 选位置   X 调换   B 返回",
                "数字根",
                "A 选择   X 交换   B 返回",
                "A 输入   Y 删除   X 确认   B 返回",
                "A 选择   X 确定   L 重置   B 返回",
                "点",
                "划",
                "A 换组   X 确认   B 返回",
                "重置",
                "选中",
                "未选",
                "书",
                "门",
                "灯",
                "上",
                "下",
                "数字",
                "面板",
                "红",
                "蓝",
                "按 A 选择两个位置交换",
            )
        ],
    )
    ints(
        "directions",
        [label(s) for s in ("北", "东北", "东", "东南", "南", "西南", "西", "西北")],
    )
    ints("angles", [label(str(i * 45) + "°") for i in range(8)])
