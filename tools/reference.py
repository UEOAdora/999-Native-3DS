import ctypes as c
import os
import shutil
import sys
import tempfile
from pathlib import Path

import numpy as np
from data import base, root
from PIL import Image

motion = "--motion" in sys.argv
attract = "--attract" in sys.argv
hud = "--hud" in sys.argv
door = 4 if "--door4" in sys.argv or hud else 5 if "--door5" in sys.argv else 0
stairs = bool(door) or "--stairs" in sys.argv
full_route = stairs or "--full" in sys.argv

os.chdir(root / "local")
core = root / "local" / "core" / "desmume_libretro.dll"
if not core.is_file():
    raise FileNotFoundError(f"Supply the Windows x64 DeSmuME libretro core at {core}")
d = c.CDLL(str(core))
p = c.c_void_p
u = c.c_uint
z = c.c_size_t
i = c.c_int16
refs = []
frame = None
fmt = 0
# Start door replays on a fresh save without touching local/base.dsv.
if door or motion or attract or "--title" in sys.argv:
    scratch = tempfile.TemporaryDirectory(
        dir=root / "local", ignore_cleanup_errors=True
    )
    os.chdir(scratch.name)
path = os.getcwd().encode()


def reg(name, ret, args, fn):
    cb = c.CFUNCTYPE(ret, *args)(fn)
    refs.append(cb)
    getattr(d, "retro_set_" + name)(cb)


logcb = c.CFUNCTYPE(None, u, p)(lambda x, y: None)


def env(cmd, data):
    global fmt
    if cmd == 15:
        kv = c.cast(data, c.POINTER(c.c_char_p))
        key = kv[0]
        if key == b"desmume_pointer_mouse":
            kv[1] = b"enabled"
            return True
        if key == b"desmume_pointer_type":
            kv[1] = b"touch"
            return True
    if cmd == 27:
        c.cast(data, c.POINTER(p))[0] = c.cast(logcb, p)
        return True
    if cmd == 10:
        fmt = c.cast(data, c.POINTER(u))[0]
        return True
    if cmd in [9, 31, 30, 38]:
        c.cast(data, c.POINTER(c.c_char_p))[0] = path
        return True
    if cmd == 3:
        c.cast(data, c.POINTER(c.c_bool))[0] = True
        return True
    return False


def vid(buf, w, h, pitch):
    global frame
    if buf:
        frame = c.string_at(buf, h * pitch), w, h, pitch


def batch(buf, n):
    if attract or (not door and not motion and (full_route or 3200 <= t < 4900)):
        audio.extend(c.string_at(buf, 4 * n))
    return n


pointer = None


def inp(port, dev, index, key):
    if dev == 6 and port == 0 and pointer:
        return {
            0: round((pointer[0] - 128) * 255),
            1: round((pointer[1] - 192) * 170),
            2: 1,
            3: 1,
        }.get(key, 0)
    return int(port == 0 and dev == 1 and key in pressed)


audio = bytearray()
reg("environment", c.c_bool, [u, p], env)
reg("video_refresh", None, [p, u, u, z], vid)
reg("audio_sample_batch", z, [p, z], batch)
reg("audio_sample", None, [i, i], lambda a, b: None)
reg("input_poll", None, [], lambda: None)
reg("input_state", i, [u, u, u, u], inp)
d.retro_init()


class Info(c.Structure):
    _fields_ = [("path", c.c_char_p), ("data", p), ("size", z), ("meta", p)]


cache = Path("stairsDS" if stairs else "fullDS" if full_route else "reference")
if door:
    cache = root / "local" / f"door{door}DS"
if hud:
    cache = root / "local" / "roomHUD"
cache.mkdir(exist_ok=True)
dest = Path(scratch.name) if attract else Path(tempfile.mkdtemp(dir=cache))
rom = dest / "base.nds"
shutil.copyfile(base, rom)
file = os.path.abspath(rom)
raw = base.read_bytes()
info = Info(file.encode(), c.cast(c.c_char_p(raw), p), len(raw), None)
d.retro_load_game.restype = c.c_bool
assert d.retro_load_game(c.byref(info))


def shot():
    buf, w, h, pitch = frame
    if fmt == 1:
        im = Image.frombytes("RGB", (w, h), buf, "raw", "BGRX", pitch)
    else:
        x = np.frombuffer(buf, "<u2").reshape(h, -1)[:, :w]
        im = Image.fromarray(
            np.stack(
                [
                    (x >> (11 if fmt == 2 else 10)) % 32 * 8,
                    (x >> 5) % (64 if fmt == 2 else 32) * (4 if fmt == 2 else 8),
                    x % 32 * 8,
                ],
                axis=-1,
            ).astype("uint8")
        )

    return im


if attract:
    from title_demo import capture

    try:
        capture(sys.modules[__name__], root / "local")
    finally:
        d.retro_unload_game()
        d.retro_deinit()
        os.chdir(root)
        scratch.cleanup()
    sys.exit(0)

if "--title" in sys.argv:
    # Obtain both original title layers without the overlaid Start sprite.
    # The private DeSmuME instance never opens a player save.
    from menu_assets import extract_title

    for t in range(420):
        pressed = (8,) if t < 340 and t % 15 < 3 else ()
        d.retro_run()
    d.retro_serialize_size.restype = z
    size = d.retro_serialize_size()
    state = c.create_string_buffer(size)
    assert d.retro_serialize(state, z(size))
    try:
        extract_title(state.raw, shot(), root / "local")
    finally:
        d.retro_unload_game()
        d.retro_deinit()
        os.chdir(root)
        scratch.cleanup()
    sys.exit(0)

if motion:
    # Preserve the actual NDS refresh time, including changes that fall
    # between samples in the small MJPEG fallback. Never record user input.
    target = root / "local/reference/ship.rgb565"
    target.parent.mkdir(exist_ok=True)
    prev = None
    try:
        with target.with_suffix(".partial").open("wb") as fp:
            for t in range(4900):
                pressed = (
                    (8,)
                    if (
                        t < 350
                        and t % 15 < 3
                        or 730 <= t < 734
                        or 990 <= t < 994
                        or t >= 2900
                        and t % 13 < 3
                    )
                    else ()
                )
                d.retro_run()
                if t >= 3200:
                    pixels, w, h, pitch = frame
                    assert (fmt, w, h, pitch) == (2, 256, 384, 512)
                    if pixels != prev:
                        fp.write((t - 3200).to_bytes(2, "little"))
                        fp.write(pixels)
                        prev = pixels
        target.with_suffix(".partial").replace(target)
    finally:
        d.retro_unload_game()
        d.retro_deinit()
        rom.unlink()
        os.chdir(root / "local")
        scratch.cleanup()
    sys.exit()

if full_route:
    from nds_route import replay

    try:
        replay(sys.modules[__name__])
    finally:
        d.retro_unload_game()
        d.retro_deinit()
        rom.unlink()
        if door:
            os.chdir(root / "local")
            scratch.cleanup()
    sys.exit()

# Deterministic playback only against the verified ACG image in a private directory.
from scipy.signal import resample_poly

d.retro_serialize_size.restype = z
state_size = d.retro_serialize_size()
checkpoints = {}


def at(n):
    global t
    assert d.retro_unserialize(checkpoints.pop(n), z(state_size))
    t = n


def go(n, key=-1, xy=None):
    global pointer, pressed, t
    for j in range(n):
        pressed = (key,) if key >= 0 and j < 4 else ()
        pointer = (xy[0], 192 + xy[1]) if xy and j < 5 else None
        t += 1
        d.retro_run()


with (cache / "opening.mjpg").open("wb") as movie:
    for t in range(16801):
        pressed = (
            (8,)
            if (
                t < 350
                and t % 15 < 3
                or 730 <= t < 734
                or 990 <= t < 994
                or t >= 2900
                and t % 13 < 3
            )
            else ()
        )
        d.retro_run()
        if t in (5786, 13200, 16800):
            checkpoints[t] = c.create_string_buffer(state_size)
            assert d.retro_serialize(checkpoints[t], z(state_size))
        if t == 1200 or t == 4200 or t == 5786 or t == 6000 or t == 14400 or t == 16800:
            shot().save(cache / f"ds{t}.png")
        if 3200 <= t < 4900 and not t % 4:
            im = shot()
            assert im.size == (256, 384)
            im.save(movie, "JPEG", quality=88, subsampling=0)
pcm = np.frombuffer(audio, "<i2").reshape(-1, 2).mean(1)
pcm = resample_poly(pcm, 80, 147)
assert 670000 < len(pcm) < 700000
(cache / "opening.pcm").write_bytes(pcm.clip(-32768, 32767).astype("<i2").tobytes())
for j in [1, 3, 2]:
    for key, n in [(9, 90), (9, 60), (-1, 150)]:
        for a in range(n):
            t += 1
            pressed = (key,) if key >= 0 and a < 4 else ()
            pointer = (243, 288) if key < 0 and a < 5 else None
            d.retro_run()
        if n == 90:
            im = shot()
            im.save(cache / f"map{j}.png")
            assert np.mean(np.asarray(im)[:192]) > 10
at(5786)
go(60)
go(60, 5)
shot().save(cache / "dsMenu.png")
go(55, 5)
go(60, 4)
shot().save(cache / "dsHistory.png")
at(13200)
for j in range(72):
    go(13, 8)
shot().save(cache / "dsTutorial.png")
at(16800)
go(100, xy=(38, 70))
shot().save(cache / "dsZoom.png")
go(60, xy=(127, 82))
for j in range(8):
    go(75, 8)
shot().save(cache / "dsPickup.png")
go(60, 11)
go(55, 8)
shot().save(cache / "dsInspect.png")
d.retro_unload_game()
d.retro_deinit()
rom.unlink()
print("NDS reference capture complete", len(pcm))
