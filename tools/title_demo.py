"""Capture only the unattended title movie from the verified local ACG ROM."""
import io
import numpy as np
from scipy.signal import resample_poly


def capture(ds, local):
    # Fresh save. Skip the boot logos, then leave the menu alone. The first
    # black frame follows its fade. Stop before the original menu returns.
    start, stop = 1631, 6031
    frames, times = io.BytesIO(), []
    previous = None
    for tick in range(stop):
        ds.pressed = (8,) if tick < 340 and tick % 15 < 3 else ()
        if tick == start:
            ds.audio.clear()
        ds.d.retro_run()
        if tick < start or ds.frame[0] == previous:
            continue
        previous = ds.frame[0]
        times.append((len(ds.audio)//4, frames.tell()))
        ds.shot().save(frames, "JPEG", quality=93, subsampling=0)

    samples = np.frombuffer(ds.audio, "<i2").reshape(-1, 2).mean(1)
    pcm = resample_poly(samples, 80, 147).round().clip(-32768, 32767).astype("<i2")
    if not (72*24000 < len(pcm) < 75*24000 and np.max(abs(pcm)) > 1000
            and len(times) > 500 and ds.shot().getbbox() is None):
        raise ValueError("Unexpected NDS title movie or audio timing")
    # Time stamps use the actual emulator sample count, including held frames.
    header = [f"#define DEMO_SAMPLES {len(pcm)}",
              f"#define DEMO_SIZE {pcm.nbytes + frames.tell()}u",
              "static const struct { unsigned sample, offset; } demoFrames[] = {"]
    origin = times[0][0]
    for sample, pos in times:
        header.append(f"{{{(sample-origin)*80//147},{pcm.nbytes+pos}}},")
    header.append("{DEMO_SAMPLES, DEMO_SIZE}};")
    (local / "title-demo.bin").write_bytes(pcm.tobytes() + frames.getvalue())
    (local / "title_demo.h").write_text("\n".join(header)+"\n", encoding="ascii")
    print("NDS title demo:", len(times), "frames,", len(pcm), "samples")
