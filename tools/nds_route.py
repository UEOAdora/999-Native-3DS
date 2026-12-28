"""Replay the ACG first-cabin route on the same core as reference.py.

Contains puzzle inputs. Route tokens are frames, button,frames or x,y,frames.
Waits include the pauses used during the original manual investigation.
Use --door4 or --door5 with --probe "60 11,100 8,100" to open the file
directory and read the first page after reaching the room. --fresh replays
the full route instead of restoring the isolated entrance state.
"""

import ctypes as c
import struct
import sys
import time
from pathlib import Path

import numpy as np


def replay(ds):
    directory = ds.cache
    route = Path(__file__).with_suffix(".txt").read_text().splitlines()
    # Blue continue marker in the lower part of either text box, RGB565.
    pixel = (5 << 11) | (22 << 5) | 19
    pattern = bytes([255, 255]) + pixel.to_bytes(2, "little") * 8 + bytes([255, 255])
    t, due, previous = -1, -1, None

    # These frames are specific to this ACG dump, core and input sequence.
    prompts = {104334: "partners", 112423: "rule", 128075: "root", 130404: "door"}
    dsv = Path("base.dsv")
    baseline = None
    writes = []

    def run(n, key=None, auto=False):
        nonlocal t, due, previous, baseline
        for j in range(n):
            t += 1
            ds.pressed = (key,) if isinstance(key, int) and j < 4 else ()
            ds.pointer = (
                (key[0], 192 + key[1]) if isinstance(key, tuple) and j < 5 else None
            )
            if auto and 0 <= t - due < 3:
                ds.pressed = (8,)
            if ds.door == 5 and 130405 <= t <= 130408:
                ds.pressed = (5,)  # Down on the door prompt
            start = time.perf_counter_ns()
            ds.d.retro_run()
            cost = (time.perf_counter_ns() - start) // 1000
            buf, w, h, pitch = ds.frame
            assert (ds.fmt, w, h, pitch) == (2, 256, 384, 512)
            pos = -1
            if auto and t - due > 25:
                pos = buf.find(pattern, 140 * pitch) // 2
                if pos >= 0:
                    due = t + 6
            if ds.door:
                if t >= 91607 and t - due > 260 and not ds.pressed:
                    if t in prompts:
                        ds.shot().save(directory / (prompts[t] + ".png"))
                    due = t + (17 if ds.door == 5 and t == 130404 else 3)
                if t >= 130404 and pos >= 0:
                    ds.shot().save(directory / f"page{t}.png")
                if t >= 2900 and t % 12 == 0 and dsv.is_file():
                    data = dsv.read_bytes()
                    if baseline is not None and baseline != data:
                        writes.append(t)
                    baseline = data
                continue
            if ds.stairs and t >= 58606 and pos >= 0:
                ds.shot().save(directory / f"page{t}.png")
            if t % 90 == 0:
                ds.shot().save(directory / f"f{t}.png")
            image = np.frombuffer(buf, "<u2").reshape(384, 256)
            if previous is None:
                previous = image
            delta = np.count_nonzero(image != previous, axis=1)
            print(
                t,
                len(ds.audio) // 4,
                cost,
                delta[:192].sum(),
                delta[192:].sum(),
                pos,
                ds.pressed[0] if ds.pressed else -1,
                file=out,
                sep=",",
            )
            previous = image

    # Optional follow-up interactions run on the isolated ACG core only.
    # Keep the pre-probe state for repeatable room comparisons.
    probe = ds.door and "--probe" in sys.argv
    state = directory / "entrance.state"

    def interact():
        sequence = sys.argv[sys.argv.index("--probe") + 1].split()
        for idx, step in enumerate(sequence):
            fields = [int(x) for x in step.split(",")]
            key = (
                tuple(fields[:2])
                if len(fields) == 3
                else fields[0]
                if len(fields) == 2
                else None
            )
            run(fields[-1], key)
            ds.shot().save(directory / f"probe{idx:02}.png")

    if probe:
        ds.d.retro_serialize_size.restype = c.c_size_t
        size = ds.d.retro_serialize_size()
        if state.exists() and "--fresh" not in sys.argv:
            run(32)
            data = state.read_bytes()
            assert len(data) == size and ds.d.retro_unserialize(
                c.create_string_buffer(data), c.c_size_t(size)
            )
            interact()
            return
    with (directory / "trace.csv").open("w") as out:
        for m in range(2900):
            run(
                1,
                8
                if (m < 350 and m % 15 < 3 or 730 <= m < 734 or 990 <= m < 994)
                else None,
            )
        run(60, 8)
        run(14640, auto=True)
        for index, sequence in enumerate(route):
            if ds.hud and index in (2, 4, 37):
                # Capture sub-screen sprites before opening the inventory again.
                ds.d.retro_serialize_size.restype = c.c_size_t
                length = ds.d.retro_serialize_size()
                state_buf = c.create_string_buffer(length)
                assert ds.d.retro_serialize(state_buf, c.c_size_t(length))
                raw = state_buf.raw
                lcd = raw.index(b"LCDM" + struct.pack("<II", 1, 0xA4000)) + 12
                obj = raw.index(b"OAMS" + struct.pack("<II", 1, 0x800)) + 12 + 1024
                (directory / f"hud{index}.bin").write_bytes(
                    raw[obj:obj + 1024] + raw[lcd + 0x60000:lcd + 0x64000]
                    + raw[lcd + 0xA0000:lcd + 0xA0200]
                )
                ds.shot().save(directory / f"s{index}.png")
                if index == 37:
                    # The book is available here. Capture unpressed keys,
                    # the rightmost LCD cell and both file index pages.
                    run(160, 1)
                    ds.shot().save(directory / "calc.png")
                    for digit in (1, 2, 3, 4, 5, 6, 7, 8, 9, 0):
                        k = (digit - 1) % 10
                        run(42, (27 + 31 * (k % 5), 109 + 31 * (k // 5)))
                        ds.shot().save(directory / f"lcd{digit}.png")
                    run(80, 1)
                    run(100, 11)
                    ds.shot().save(directory / "files.png")
                    run(60, 7)
                    ds.shot().save(directory / "files2.png")
                    return
            if not ds.hud:
                ds.shot().save(directory / f"s{index}.png")
            for step in sequence.split():
                a = [int(x) for x in step.split(",")]
                key = tuple(a[:2]) if len(a) > 2 else a[0] if len(a) > 1 else None
                due = -999
                run(a[-1], key, auto=True)
        if ds.door:
            run(96000, auto=True)
            assert baseline is not None
            print("Observed DSV changes after startup (every 12 frames)", writes)
        elif ds.stairs:
            run(33000, auto=True)
    ds.shot().save(directory / f"s{len(route)}.png")
    if probe:
        data = c.create_string_buffer(size)
        assert ds.d.retro_serialize(data, c.c_size_t(size))
        state.write_bytes(data.raw)
        interact()
    if not ds.door:
        (directory / "audio.pcm").write_bytes(ds.audio)
    print(f"Captured {t + 1} frames. Verify the final screenshot in {directory}.")
