"""Make an offline comparison page from the local build, without copying game data."""
import csv
from html import escape
from pathlib import Path

from PIL import Image

root = Path(__file__).resolve().parents[1] / "local" / "legacy"
page = """<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>999 · 画面素材对照</title>
<style>
*{box-sizing:border-box}body{max-width:1220px;margin:auto;padding:32px 18px 54px;background:#071522;color:#eaf6fe;font:15px/1.65 "Microsoft YaHei",sans-serif}
header{border-top:3px solid #58d5ce;padding:24px 0 12px}b{color:#68e4db;font-weight:600}h1{font-size:28px;line-height:1.25;margin:.4em 0}
p,small{color:#abc6dc}details{margin:14px 0;background:#0d2234;border:1px solid #2b4761;border-radius:8px}
summary{padding:18px;color:#9debe4;cursor:pointer;font-size:17px}summary span{float:right;font:16px monospace;color:#ffd496}
section{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,490px),1fr));gap:14px;padding:0 14px 14px}
article{padding:14px;background:#081a29;border-radius:6px;min-width:0}h3{font-size:14px;margin:0 0 9px;overflow-wrap:anywhere}
figure{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin:0 0 6px}a{min-width:0;text-decoration:none;text-align:center;color:#d5e4f2}
i{display:grid;place-items:center;background:#040b14;border-radius:4px;min-height:105px;height:calc(100% - 30px)}
img{max-width:100%;height:auto}a:first-of-type img{image-rendering:pixelated}a:hover{color:#ffd496}
figure:has(a:nth-child(3)){grid-template-columns:repeat(3,1fr)}
figure:has(a:nth-child(3)) img{image-rendering:pixelated}
.wide{grid-column:1/-1}a{font-size:13px}img{max-height:490px;object-fit:contain}
small{display:block;overflow-wrap:anywhere}
</style>
<header><b>999　 /　NATIVE 3DS</b><h1>画面素材对照</h1>
<p>左侧为原始素材。若有旧版可对照，中间为 0.3，右侧为本次打包贴图。点击可查看原尺寸。小图标统一按像素放大，实际显示由主机采样。</p>
<p>目录预览不含运行时的页码和光标。道具图标和模型贴图可能包含谜题线索，首次游玩请谨慎展开。</p>
<p>角色和主场景沿用 PC 版。道具贴图在运行时随模型旋转，按钮和图标按触屏原位置显示。图册只用于本地校对。</p></header>
"""


def build():
    groups = {k: [] for k in ["文件与计算器", "调查按钮", "双屏标题", "船舱地图", "汉化线索", "独立重制的道具图标", "其他手持图标", "PC 道具贴图"]}
    for folder, target in [("", "2x"), ("hud/", "3x")]:
        with (root / folder / "inventory.csv").open(encoding="utf-8-sig") as stream:
            for row in csv.DictReader(stream):
                name = row["file"]
                source = row["source"]
                if name=="launcher.png":
                    kind="双屏标题"
                elif folder and name.startswith(("files-","calculator","tab-")):
                    kind = "文件与计算器"
                elif folder and name.startswith("icon-"):
                    kind = "独立重制的道具图标" if "独立底图" in row["processing"] else "其他手持图标"
                elif folder:
                    kind = "调查按钮"
                elif name.startswith("title-"):
                    kind = "双屏标题"
                elif name.startswith("map-"):
                    kind = "船舱地图"
                else:
                    kind = "汉化线索" if source.startswith("NDS") else "PC 道具贴图"
                images = []
                versions = [(folder+"source", "原图", ""), (folder+target, "本次贴图", "new_")]
                prev="../legacy-gen/before/"+folder+target
                if folder and (root/prev/name).is_file():
                    versions.insert(1,(prev,"0.3","new_"))
                for part, title, prefix in versions:
                    link = part + "/" + name
                    with Image.open(root / link) as im:
                        w, h = im.size
                        assert w == int(row[prefix+"width"]) and h == int(row[prefix+"height"])
                    width = int(row["new_width"])
                    if name.startswith("icon-"):
                        width=144
                    images.append(f'<a href="{escape(link)}" target="_blank"><i><img loading="lazy" width="{width}" src="{escape(link)}" alt="{title}"></i>{title}　{w}×{h}</a>')
                method = row.get("processing", "")
                detail = ""
                if kind=="独立重制的道具图标":
                    detail=f'　<a href="hud/detail/{escape(name)}" target="_blank">查看合成大图</a>'
                width_cls = "wide" if int(row["width"])>=250 or kind=="调查按钮" else ""
                groups[kind].append(f'<article class="{width_cls}"><h3>{escape(source)}</h3><figure>{"".join(images)}</figure><small>{escape(name)}　·　{escape(method)}{detail}</small></article>')
    output = [page]
    for j, (kind, cards) in enumerate(groups.items()):
        output.append(f'<details{" open" if not j else ""}><summary>{kind}<span>{len(cards)}</span></summary><section>')
        output.extend(cards)
        output.append("</section></details>")
    output.append("</html>")
    (root/"index.html").write_text("\n".join(output), encoding="utf-8")
    print({key:len(value) for key, value in groups.items()})


if __name__ == "__main__":
    build()
