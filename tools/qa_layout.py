"""Prepare independent Azahar test profiles before startup. Never edit the play profile."""

import argparse
import re
import shutil
import struct
import subprocess
from pathlib import Path


def geometry(screen, width, x, y, w, h):
    # QWidget::saveGeometry v3, no maximized or fullscreen state.
    frame = (x, y, x + w - 1, y + h - 1)
    client = (x + 8, y + 32, x + w - 9, y + h - 9)
    raw = struct.pack(
        ">IHH9iBB5i", 0x1D9D0CB, 3, 0, *frame, *client, screen, 0, 0, width, *client
    )
    return b"@ByteArray(" + b"".join(b"\\x%02x" % v for v in raw) + b")"


def configure(path, position):
    raw = path.read_bytes()
    if not (path.parent / "qt-config.before-secondary.ini").exists():
        (path.parent / "qt-config.before-secondary.ini").write_bytes(raw)
    updated, n = re.subn(
        rb"(?m)^UILayout\\geometry=[^\r\n]*",
        lambda _: b"UILayout\\geometry=" + position,
        raw,
    )
    if n != 1:
        raise ValueError("Missing Qt main window geometry")
    if updated != raw:
        path.write_bytes(updated)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("screen", type=int)
    p.add_argument("width", type=int)
    p.add_argument("area", type=int, nargs=4)
    p.add_argument("--launch", type=int, choices=[4, 5], nargs="*", default=[])
    p.add_argument("--standalone", type=Path)
    p.add_argument("--replay", action="store_true")
    p.add_argument("--opening", action="store_true")
    p.add_argument("--cinema", action="store_true")
    p.add_argument("--campaign", action="store_true")
    args = p.parse_args()
    x, y, w, h = args.area
    if w < 1000 or h < 640:
        raise ValueError("The secondary desktop is too small for two instances")
    for i, name in enumerate(["doors", "cold"]):
        if args.launch and i + 4 not in args.launch:
            continue
        cfg = (
            Path(__file__).resolve().parents[1]
            / "local"
            / "qa"
            / name
            / "user/config/qt-config.ini"
        )
        if args.standalone:
            source = cfg.parents[2]
            profile = "guest" if i else "clean"
            folder = source.with_name(profile)
            cfg = folder / "user/config/qt-config.ini"
            if not cfg.exists():
                folder.mkdir(exist_ok=True)
                for src in source.iterdir():
                    if src.is_file() and src.suffix.lower() in (
                        ".exe",
                        ".dll",
                        ".pak",
                        ".ini",
                        ".dat",
                        ".bin",
                    ):
                        shutil.copyfile(src, folder / src.name)
                shutil.copytree(
                    source / "plugins", folder / "plugins", dirs_exist_ok=True
                )
                cfg.parent.mkdir(exist_ok=True, parents=True)
                tmp = (source / "user/config/qt-config.ini").read_bytes()
                tmp = tmp.replace(
                    (name + "/user/").encode(), (profile + "/user/").encode()
                )
                cfg.write_bytes(tmp)
            for key in ("sdmc", "nand"):
                text = cfg.read_text(encoding="utf8").replace(chr(92), "/")
                if not re.search(
                    rf"(?m)^{key}_directory=.*qa/+{profile}/+user/+{key}/+$", text
                ):
                    raise ValueError(f"Unexpected {key} configuration")
                (folder / "user" / key).mkdir(exist_ok=True)
            if any(
                f.stat().st_size > 1 << 20
                for f in (folder / "user/sdmc").glob("native999*.bin")
            ):
                raise ValueError("Standalone run must not use SD resource packs")
        box = (x + i * (w // 2) + 12, y + 16, w // 2 - 24, h - 32)
        configure(cfg, geometry(args.screen, args.width, *box))
        print(cfg.parents[2].name, box)
        if i + 4 in args.launch:
            folder = cfg.parents[2]
            game = args.standalone or folder.parents[1] / (
                "999-Cinema.3dsx"
                if args.opening
                else "999-Campaign.3dsx"
                if args.campaign
                else "999-StoryCinema.3dsx"
                if args.cinema
                else "999-Replay.3dsx"
                if args.replay
                else f"999-World{i + 4}.3dsx"
            )
            if not game.is_file():
                raise FileNotFoundError(game)
            # A rebuild replaces the SD files atomically. The old hard links
            # in an isolated profile can still refer to the previous generation.
            source = next(folder.parents[1].glob("azahar-*/user/sdmc"))
            for bank in () if args.standalone else ("cinematics", "exhibits"):
                src = source / f"native999-{bank}.bin"
                dst = folder / "user/sdmc" / src.name
                if not src.is_file():
                    raise FileNotFoundError(src)
                if dst.exists() and src.samefile(dst):
                    continue
                tmp = dst.with_suffix(".sync")
                if tmp.exists():
                    raise FileExistsError(tmp)
                try:
                    tmp.hardlink_to(src)
                except OSError:
                    shutil.copyfile(src, tmp)
                tmp.replace(dst)
            si = subprocess.STARTUPINFO()
            si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            si.wShowWindow = 4  # SW_SHOWNOACTIVATE
            proc = subprocess.Popen(
                [str(folder / "azahar.exe"), str(game)],
                startupinfo=si,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            (folder / "world.pid").write_text(str(proc.pid))
            print("Started", folder.name, proc.pid)
