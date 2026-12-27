"""Import only the local PC edition's A01 tracks and cutscenes."""

import io, subprocess, re
import soundfile as sf
import numpy as np
from scipy.signal import resample_poly


def track_pcm(raw):
    samples, hz = sf.read(io.BytesIO(raw), dtype="float32", always_2d=True)
    mono = resample_poly(samples.mean(1), 24000, hz)
    return np.rint(mono * 32767).clip(-32768, 32767).astype("<i2")


def import_media(resource, out, tokens, token, emit, array, blob):
    for n in "SE_SYS_CLICK SE_GEN_RED_OK SE_A41D_LOCK_DIAL SE_GEN_ITEM_GET".split():
        token(":" + n)
    sound = []
    for i, t in enumerate(tokens):
        if not t.startswith((":SE_", ":M04_BGM_")):
            continue
        n = t[1:]
        raw = resource("/sound/" + n + ".ogg")
        assert raw, n
        pcm = track_pcm(raw)
        loop = (
            n.startswith("M04")
            or n.endswith("_LOOP")
            or n in ("SE_A01D_M_AIR", "SE_A01D_M_WIND", "SE_A01B_SHIP_CREAK")
        )
        sound.append((i, blob(pcm.tobytes()), len(pcm), int(loop)))
        emit(f"#define S_{n} {i}")
    array("Track", "tracks", sound)
    frames = []
    films = []
    for i, n in enumerate(
        [
            "opening_ship_020",
            "tpproom_water_010",
            "seekawayout_010",
            "tpproom_exit_010",
            "youfoundit_010",
        ]
    ):
        if not i:
            pcm = (out / "reference/opening.pcm").read_bytes()
            mj = (out / "reference/opening.mjpg").read_bytes()
        else:
            raw = resource("/movie/" + n + ".avi")
            assert raw[:4] == b"RIFF"
            path = out / (n + ".avi")
            path.write_bytes(raw)

            def convert(*args):
                return subprocess.check_output(
                    ["ffmpeg", "-v", "error", "-i", str(path), *args, "pipe:1"]
                )

            pcm = convert("-vn", "-ac", "1", "-ar", "24000", "-f", "s16le")
            mj = convert("-an", "-vf", "fps=10", "-q:v", "8", "-f", "mjpeg")
        start = len(frames)
        for m in re.finditer(b"\xff\xd8.*?\xff\xd9", mj, re.S):
            b = m.group()
            from PIL import Image

            assert Image.open(io.BytesIO(b)).size == ((960, 544) if i else (256, 384))
            frames.append((blob(b), len(b)))
        assert abs((len(frames) - start) * (4800 if i else 3200) - len(pcm)) < 24000
        films.append(
            (
                tokens.index(":" + n) if i != 2 else -1,
                start,
                len(frames) - start,
                blob(pcm),
                len(pcm) // 2,
            )
        )
    array("Clip", "filmFrames", frames)
    array("Film", "films", films)
    print("Imported", len(sound), "tracks and", len(frames), "video frames")
    return films[0][3], films[0][4] * 2
