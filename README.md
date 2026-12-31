# 999 Native 3DS

在 Azahar 中体验《极限脱出 9小时 9人 9扇门》的双屏叙事。程序在本地读取玩家自备的 NDS 汉化版和 PC 版，使用 NDS 的剧情分支、触摸调查和终盘数独，配合 PC 版的高清场景、角色立绘与日语或英语配音。

**这里仅提供非官方项目源码和构建说明。** 仓库不提供游戏镜像、游戏文本包、汉化补丁、语音、音乐、图片、视频、存档、模拟器或可直接运行的游戏。请只使用有权使用的副本，勿上传或分发生成的游戏文件。原作与汉化内容的权利归各自权利人所有。

> **English** · Unofficial source-only project for Azahar on Windows. Build locally with your own compatible ACG Chinese DS copy and PC game data. Chinese text with Japanese voices by default. Use `-Image -Voice en` or `-Cia -Voice en` for English voices and separate saves. No game files or prebuilt image are distributed. Physical 3DS hardware is unsupported.

[Beta 0.4.12 更新日志](CHANGELOG.md#beta-0412-分包测试版) · 新增[小体积 CIA 与 SD 数据包](#小体积-cia-与-sd-数据包)。保留原存档，资源不变时只需更新约 39 MiB 的 CIA。

[Beta 0.4.11 更新日志](CHANGELOG.md#beta-0411) · 修复赌场门锁显示，改进货物室数字锁的输入反馈。

[Beta 0.4.10 更新日志](CHANGELOG.md#beta-0410) · 修复蒸汽机房转盘换位、对齐与通关判定，恢复多处原版机关素材。

[Beta 0.4.9 更新日志](CHANGELOG.md#beta-049) · 启动时检查 DSP 固件，异常时可以重新检测或静音继续。

[Beta 0.4.6 更新日志](CHANGELOG.md#beta-046) · 修复赌场 2 号老虎机取卡，支持为 3DSX 和 CIA 选择英文配音。

[Beta 0.4.5 更新日志](CHANGELOG.md#beta-045) · 在「系统设置 → 正文字体」中选择宋体或点阵。

默认使用与菜单一致的宋体。选中「正文字体」后，用方向键左右切换，或直接触摸带有「淳平」示例的按钮。按 **A** 保存，按 **B** 取消，按 **X** 将全部设置恢复为默认值。切换字体可能改变长句的换行位置，菜单按钮字体保持不变。

标题菜单保持静音，约 20 秒不操作会进入双屏演示片。按键或触摸可跳过，播放结束会返回菜单。演示片跟随音乐音量，在分支地图、存档和设置页面不会启动。此功能用于独立 3DSX 和 CIA。

首次打包会从本地汉化镜像录取演示片，生成 `local/title-demo.bin` 与 `local/title_demo.h`。两个文件需成对保留。正文按 `tools/story_codes.txt` 的汉化字库索引在本机生成，表中问号代表未指定映射，使用原字形。字形缓存不写入存档。

[Beta 0.4.1 更新日志](CHANGELOG.md#beta-041) · 密室左右转向、下键返回和触摸黄色描边。

[Beta 0.4 更新日志](CHANGELOG.md#beta-04) · 修正剧情背景缺失、密室转场花屏相关的纹理参数，以及立体画册的初始视角。实机花屏仍待反馈设备复测。

## 游玩与进度

- 上屏显示角色和对白，下屏显示旁白、调查场景与触摸操作。开场倒计时、船体爆炸、剧情影片和片尾会完整播放，按键和触屏都不能提前结束。回到对白后，仍可点按补齐文字或进入下一句。
- 按 **SELECT** 打开分支地图。只可跳转到已到达的节点，确认跳转前会记录当前位置。通过「特别 → 跳转前」可以返回。
- 按 **START** 存取进度。提供 12 个手动栏和 4 个轮换自动栏。模拟 SD 卡保存进度与设置，请另行备份。无法直接导入 NDS 存档。
- 按 **上** 查看对话记录，按 **Y** 重听配音。剧情中按 **下** 打开菜单。密室调查时按 **十字键上** 循环切换左下角的手持道具，按 **左右** 转向。出现向下箭头时按 **下** 返回上一层，否则按 **下** 打开菜单。也可用 **ZL** 打开菜单。直接触摸下屏物件进行调查，命中后短暂显示黄色描边。部分视角可点「调查」选择额外对象。用 **L** 看道具、**R** 看文件、**X** 看房间地图、**Y** 打开计算器。

已用自动路线验证六个结局，流程图覆盖 63 个节点。部分角色动作、机关界面、图片、音效及构图有差异，尚未逐句核完配音或按正常阅读速度通关全部路线。建议分栏保存。

## 本地构建

已测试 Windows x64、Python 3.12 和 Azahar 2127.1.1（DSP HLE）。默认单文件版为 3DSX，另可构建实验性 CIA。CIA 已在 Azahar 验证安装和启动，尚未在 3DS 实机验证。

**音频启动排查**　实机启动时检查 SD 卡上的 `/3ds/dspfirm.cdc`。若提示固件缺失、读取或校验失败，请在本机重新导出固件。

1. 按 **L + 十字键下 + SELECT** 打开 Rosalina（如改过快捷键，请用自定义组合）。
2. 选择 **Miscellaneous options… → Dump DSP firmware**。等待导出成功，再按 B 退出 Rosalina。
3. 回到提示页按 **A** 重新检测。也可以按 **B** 静音继续，或触摸对应按钮。静音仅本次有效，下次启动会重新检测。

若提示音频初始化失败，先重启主机。校验通过代表文件结构及分段数据通过检查，无法保证系统服务、扬声器或音量设置正常。Citra 和 Azahar 可在没有固件文件时使用模拟器音频。请勿在实机放入空白占位文件。

如遇 ARM11 异常，请记录是在安装器写入期间、选中 HOME 图标时，还是启动后发生，并保留安装器名称、配音版本、文件校验值和按 A 保存的崩溃转储。若游戏尚未启动，游戏内音频初始化尚未执行。

**可选 CIA 构建**　完成下方环境准备后，把 [makerom 0.19.0](https://github.com/3DSGuy/Project_CTR/releases/tag/makerom-v0.19.0) 和 [bannertool 1.2.3](https://github.com/carstene1ns/3ds-bannertool/releases/tag/1.2.3) 的可执行文件放在 `local/cia/` 或 PATH。使用 64 位工具，运行 `./Build.ps1 -Cia` 生成 `local/999-Native.cia`。在 Azahar 中使用「安装 CIA」，再从已安装的应用启动。该版本与同配音的正式 3DSX 共用同一张模拟 SD 卡上的存档和设置，切换前建议备份。不要分发生成包。

1. 把本仓库和 [999-Nonary-Integrator](https://github.com/UEOAdora/999-Nonary-Integrator) 克隆到同一父目录。后者提供脚本解析、资源读取和语音对齐表。
2. 同级新建 `NDS`，放入日版底本的 ACG 汉化镜像。版本必须匹配相邻项目 `resources.py` 的 `ROM_SHA`。同级 `ZETNG` 放入 PC 游戏目录，工具会按 `ze1_data.bin` 查找并校验资源。当前 3DS 构建只验证过这一组输入。
3. 将下列依赖准备到本仓库的 `local` 目录。将 FFmpeg 加入 PATH，并确认系统安装了微软雅黑常规（`msyh.ttc`）和宋体（`simsun.ttc`）。请为中间缓存、影片和最终镜像留足磁盘空间。
4. 在项目根目录打开 PowerShell，运行下方构建命令。首次导入会使用 DeSmuME 读取本地镜像的临时副本并生成原版参考画面。

```text
workspace/
  NDS/                          自备的 .nds 文件
  ZETNG/                        含 ze1_data.bin 的 PC 游戏目录
  999-Nonary-Integrator/
  999-Native-3DS/
    Build.ps1
    local/
      azahar-2127.1.1/          仅放一个 azahar-* 便携目录
        azahar.exe
        user/sdmc/              首次运行模拟器后确认该目录存在
      core/desmume_libretro.dll  Windows x64
      opt/devkitpro/
        devkitARM/              GCC 16.1.0，包含 ARMv6K FPU 库和 3dsx.ld
        libctru/                含 libctru、Citro2D、Citro3D
        portlibs/3ds/include/   mbedtls/sha256.h（mbedTLS 2.x）
        portlibs/3ds/lib/       libturbojpeg.a、liblz4.a 和 libmbedcrypto.a
```

```powershell
py -3.12 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\Build.ps1 -Image -Reimport
.\.venv\Scripts\python.exe tools\image_pack.py --verify local\999-Standalone.3dsx
.\Play.cmd
```

默认日配（`-Voice jp`）。中文界面搭配英文配音可运行 `./Build.ps1 -Image -Voice en` 或 `./Build.ps1 -Cia -Voice en`。两种语言的构建输出文件名相同，切换前请另存成品，建议分别使用独立构建目录。英配 CIA 使用独立应用 ID。英配存档以 `native999-eng-` 开头，日配以 `native999-a01-` 开头。同一配音的 3DSX 与 CIA 在同一模拟 SD 卡上共用进度，请先备份。

后续仅改运行时代码时可用 `./Build.ps1 -Image` 复用缓存。构建脚本也接受 `-Python` 和 `-Zig` 指定工具路径。单文件版约 3.29 GiB，内含个人本地导入的资源，请勿提交至 Git。

### 小体积 CIA 与 SD 数据包

#### 第一次使用或从单文件版切换

1. 完全退出游戏。将 SD 卡根目录的 `native999-*.bin` 全部备份到电脑，包含进度、流程图和设置。保留卡上旧存档。
2. 选择与旧存档相同的配音。jp 是中文日配，en 是中文英配。两种配音各自保存进度。
3. 将所选目录下 SD 内的 3ds 文件夹合并到卡根目录。模拟器内的目标路径是 `sdmc/3ds/Nonary999/`，实机路径是 `SD:/3ds/Nonary999/`。该目录下直接放置 .bin 文件和清单。保留原有 3ds 文件夹的其他内容，不要多套一层 SD 文件夹。
4. 安装同配音小 CIA。它与同配音原 CIA 使用相同的应用 ID，请勿提前卸载。原 3DSX 玩家也可直接使用同一张卡上的旧档。模拟器需使用同一个虚拟 SD 目录。
5. 进入“继续游戏”或“读取存档”确认原进度。若找不到，请先退出并核对配音、卡根目录及备份，不要先保存新游戏。

#### 后续更新

- 仅有程序改动时，直接覆盖安装同配音的新 CIA。
- 有增量包时，先核对起始版本和配音，再将增量 SD 内的 3ds 文件夹合并到原卡，最后安装配套 CIA。跨版本或缺少基线时，请用对应的完整数据包。不要清空旧资源文件夹，两种配音可能共用文件。
- 分包不会减少首次需要复制的资源总量。首次切换时请预留足够空间，原 CIA 被替换前旧版仍占空间。
- 游戏启动仅快速检查文件、长度与标识。需要完整校验时，在电脑上使用 `tools/sd_update.py` 检查完整数据包或卡根目录。

#### 分包构建及增量导出

沿用单文件构建的本地资源与画质选项，为每个版本和配音指定独立的输出目录。程序输出为 `local/999-Split.cia`。以下示例使用日配，英配请改用 en 和独立目录。保留同配音上一版清单。增量导出会校验新版全包，只将新增资源块与清单写入空的输出目录。若工具报告 `No new blocks. CIA-only update.`，已装有该基线数据的玩家只需更新 CIA。资源索引已编入 CIA，玩家无需运行脚本。

    ./Build.ps1 -SplitCia -Voice jp -DataRoot local/jp/SD
    python tools/sd_update.py jp local/jp/SD
    python tools/sd_update.py jp local/jp/SD --previous local/old/SD/3ds/Nonary999/jp.json --output local/patch/SD
    python tools/test_sd_pack.py

### 可选的本地超分

如果本机已有经过核对的发行版素材快照，需同时保留私有的 `local/pinned-art.json` 和 `local/release-art/`。普通 `-Image` 和 `-Cia` 构建检测到该清单时，会先核对本机资源索引和快照的 SHA-256，再使用快照中的常驻资源、调查界面、工具页、图标、横幅和完整 RomFS。清单的键为 `tools/pinned_art.py` 中列出的文件名，值为小写十六进制摘要。校验失败会停止构建。仅将该模式用于资源布局一致的程序更新，修改游戏数据后需重新核对快照。显式指定 `-SuperResolution` 或 `-Illustrated` 会改用下面的素材生成流程。未配置清单的环境沿用原流程。

普通构建使用 Lanczos 放大标题、船舱地图和道具模型贴图。支持 Vulkan 的 Windows 电脑可以在上面的 Python 环境中安装可选依赖，再启用 Real-ESRGAN。推理只发生在构建时，3DS 运行时按需读取贴图。两种打包格式都可使用同一份缓存。

```powershell
.\.venv\Scripts\python.exe -m pip install realesrgan-ncnn-py==2.0.0
.\Build.ps1 -Image -SuperResolution
.\Build.ps1 -Cia -SuperResolution
```

打开 `local/legacy/index.html` 可对照原图、增强图和来源，含解谜剧透。可单独运行 `tools/art_catalog.py` 重建图册。手写纸条保留汉化笔迹，照片背面按原线索重新排字。调查按钮和手持图标采用 Scale3x 与透明边缘处理，按原触控区域绘制。全尺寸 PC 背景与人物立绘沿用原资源。所有生成图像、索引和镜像仅供本地使用。取消超分并重建全部资源可运行 `./Build.ps1 -Image -Reimport`。

已有本地审定图稿的开发环境可以使用 `-Illustrated`，搭配 `-Image` 或 `-Cia`。这个选项会校验 `local/legacy-gen/checked.json` 中的图稿，重新排印文件目录和计算器，并把汉化版的字迹、图案和立体模型投影合成到道具图标上。普通构建无需这组本地图稿。使用 `python tools/check_legacy_pack.py` 检查已生成的独立版和图集。

后续密室的道具检查沿用 NDS 汉化版各道具的初始朝向。按 Y 查看，方向键或拖动旋转，按 X 放大，再次打开恢复原始角度。部分图形需要换角度观察。首间密室保留针对汉化纸条与照片调整过的阅读视角。主机端可编译 `tools/test_item_view.c`（包含路径为 `local`），以 `native999-exhibits.bin` 的路径为唯一参数运行视角回归测试。

## 测试与反馈

[开发与测试记录](DEVELOPMENT.md) 包含控制说明、存档恢复、构建细节和测试范围，**涉及解谜和结局剧透**。其中的 HTML 对照页需在本地生成截图和日志后查看。自动测试构建使用独立存档环境，请勿用它游玩。

如遇问题，请在 [Issues](https://github.com/UEOAdora/999-Native-3DS/issues) 提交模拟器版本、渲染后端、所在章节、复现步骤以及预期和实际表现。请勿附上镜像、游戏资源、个人路径或完整存档。
