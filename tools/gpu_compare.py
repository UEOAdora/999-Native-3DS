"""Compare automated 3DSX framebuffer dumps in two portable Azahar profiles.

From the project root on Windows, run python tools/gpu_compare.py for Old 3DS
or python tools/gpu_compare.py local/999-World5.3dsx --new for New 3DS.
Use a standalone -Image test build with dumpFrame enabled. World routes
resuming at the door need the matching QA save from local/qa/doors.
"""
import argparse
import re
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

import numpy as np
from PIL import Image

LOCAL = Path(__file__).resolve().parents[1] / "local"


def launch(root, api, image, new):
    source, = LOCAL.glob("azahar-*")
    dest = root / ("software" if api == 0 else "opengl")
    shutil.copytree(source, dest, ignore=shutil.ignore_patterns("user"))
    config = Path("user/config/qt-config.ini")
    ini = (source / config).read_text(encoding="utf-8")
    settings = dict(graphics_api=api, resolution_factor=1, volume=0,
                    is_new_3ds=str(new).lower(), simulate_3ds_gpu_timings="true",
                    use_limit_frames_ahead_of_gpu="true", async_presentation="false",
                    pauseWhenInBackground="false", firstStart="false",
                    log_filter="*:Info Debug.Emulated:Debug")
    for folder in ("nand", "sdmc"):
        path = dest / "user" / folder
        path.mkdir(parents=True)
        settings[folder + "_directory"] = path.as_posix() + "/"
    if image.name in ("999-World4.3dsx", "999-World5.3dsx"):
        saves = list((LOCAL / "qa/doors/user/sdmc").glob("native999-test-world-door-*.bin"))
        if not saves:
            raise FileNotFoundError("Missing QA door save in local/qa/doors/user/sdmc")
        for save in saves:
            shutil.copyfile(save, dest / "user/sdmc" / save.name)
    for key, value in settings.items():
        for name, val in [(key + r"\default", "false"), (key, value)]:
            ini, count = re.subn("^" + re.escape(name) + "=.*$",
                                 lambda _: f"{name}={val}", ini, flags=re.M)
            if count != 1:
                raise ValueError(name)
    (dest / config).parent.mkdir()
    (dest / config).write_text(ini, encoding="utf-8")
    info = subprocess.STARTUPINFO()
    info.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    info.wShowWindow = subprocess.SW_HIDE
    return subprocess.Popen([dest / "azahar.exe", image], cwd=dest, startupinfo=info)


def frames(folder):
    data = {}
    rows = {}
    with (folder / "user/log/azahar_log.txt").open("rb") as log:
        for line in log:
            if b"world-fail" in line:
                raise RuntimeError(line.decode(errors="replace").strip())
            if b"Native999 complete " in line:
                print(folder.name, "route complete")
            m = re.search(rb"PIX sdmc:/([\w-]+)\.raw (\d+) (\d+) ([0-9A-F]{320})", line)
            if not m:
                continue
            key = m[1].decode()
            y, x = int(m[2]), int(m[3])
            if key not in data or (y, x) == (0, 0):
                data[key] = np.zeros((480, 400), dtype=np.uint16)
                rows[key] = set()
            rows[key].add((y, x))
            data[key][y, x:x+80] = np.frombuffer(bytes.fromhex(m[4].decode()), ">u2")
    result = {}
    for name, a in data.items():
        # The tail of the emulator's buffered log may be lost at timeout.
        # Crop to complete scanlines instead of interpreting gaps as black.
        height = next((y for y in range(480) if any(
            (y, x) not in rows[name] for x in range(0, 400 if y < 240 else 320, 80)
        )), 480)
        if height < 470:
            print(folder.name, name, "incomplete, skipped", height)
            continue
        a = a[:height]
        rgb = np.stack([a >> 11 << 3, (a >> 5 & 63) << 2, (a & 31) << 3], -1)
        result[name] = rgb.astype(np.uint8)
        Image.fromarray(result[name]).save(folder / (name + ".png"))
    return result


def run(image, seconds, new):
    if not image.is_file():
        raise FileNotFoundError(image)
    root = Path(tempfile.mkdtemp(dir=LOCAL, prefix="gpu-test-"))
    print(root, flush=True)
    processes = []
    try:
        for api in (0, 1):
            processes.append(launch(root, api, image.resolve(), new))
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if all(p.poll() is not None for p in processes):
                break
            time.sleep(1)
    finally:
        for p in processes:
            if p.poll() is None:
                p.terminate()
            p.wait()
    compare(root)


def compare(root):
    for backend, api in (("software", "Software"), ("opengl", "OpenGL")):
        with (root / backend / "user/log/azahar_log.txt").open("rb") as f:
            header = f.read(32768).decode(errors="replace")
        for setting in (f"Renderer_GraphicsAPI: {api}", "Renderer_UseResolutionFactor: 1",
                        "Renderer_Simulate3DSGPUTimings: true"):
            if setting not in header:
                raise ValueError(f"{backend} log does not confirm {setting}")
    a, b = [frames(root / n) for n in ("software", "opengl")]
    print("Unpaired", sorted(a.keys() ^ b.keys()))
    if not a.keys() & b.keys():
        raise RuntimeError("No paired frames, check logs")
    for key in sorted(a.keys() & b.keys()):
        h = min(len(a[key]), len(b[key]))
        diff = abs(a[key][:h].astype(int) - b[key][:h])
        print(key, f"{h}/480 rows", "pixels with channel difference >=64",
              int((diff.max(axis=2) >= 64).sum()), "MAE top/bottom",
              *(round(float(x.mean()), 3) for x in (diff[:240], diff[240:, :320])))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, nargs="?", default=LOCAL / "999-World4.3dsx")
    parser.add_argument("--seconds", type=int, default=180)
    parser.add_argument("--report", type=Path, help="Reprocess a previous gpu-test directory")
    parser.add_argument("--new", action="store_true")
    args = parser.parse_args()
    if args.report:
        compare(args.report)
    else:
        run(args.image, args.seconds, args.new)
